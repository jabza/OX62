// The whole way from sound to words: finding the signal, lining up with it, following the knob, and what
// happens when the radio sends or goes somewhere else.
#include <optional>

#include "check.hpp"
#include "digital/text/text_reader.hpp"
#include "made_text.hpp"
#include "until.hpp"

using namespace ox::digital::text;
using ox::Loop, ox::wait_for;
using ox::digital::Clock, ox::digital::Finds, ox::digital::Sound, ox::digital::Start, ox::digital::Words,
    ox::digital::rate;

namespace {
struct Listening {
    Loop loop;
    Clock clock;
    std::string text;
    std::vector<std::string> calls;
    std::vector<Quality> quality;
    std::vector<float> signals, marks;  // where the reader put the mark
    double last_time = 0;
    bool on_air = false;
    float reach_hz;
    double at_s = 1000;
    std::unique_ptr<TextReader> reader;

    Listening(const std::string& mode, const std::string& kind, float mark_hz, bool squelch = true) {
        Finds finds;
        finds.words = [this](const Words& w) {
            text += w.text;
            calls.insert(calls.end(), w.calls.begin(), w.calls.end());
            CHECK(w.time >= last_time);
            last_time = w.time;
        };
        TextLinks links;
        links.on_air = [this] { return on_air; };
        links.quality = [this](Quality q) { quality.push_back(q); };
        links.signals = [this](const std::vector<float>& s) { signals = s; };
        links.mark = [this](float hz) {
            marks.push_back(hz);
            reader->mark(hz);  // as Digital does
        };
        const TextKind k = mode_called(mode).reads(kind);
        reach_hz = k.reach_hz;
        reader = std::make_unique<TextReader>(
            Start{loop, clock, kind, {"Q0ABC", "", ""}, mark_hz, false, finds}, k, squelch, links);
    }
    // In pieces of a second, as a test can't wait as long as the sound takes.
    void hear(const Samples& sound, bool anew = false) {
        for (size_t i = 0; i < sound.size(); i += rate) {
            const size_t n = std::min<size_t>(rate, sound.size() - i);
            reader->hear({at_s, anew && i == 0, std::span(sound).subspan(i, n)});
            at_s += static_cast<double>(n) / rate;
        }
    }
    bool reads(const std::string& what, int limit_ms = 30'000) {
        const bool there = wait_for(loop, limit_ms, [&] { return text.find(what) != text.npos; });
        if (!there) std::printf("read: %s\n", text.c_str());
        return there;
    }
};

Samples signal(const std::string& mode, const std::string& kind, const std::string& text, float hz) {
    return at(at_zero(mode_called(mode).sends(kind, text).wave.samples), hz);
}
// With some noise, and a few seconds before and after it.
Samples alone(const Samples& s, double before = 4, double after = 4, double snr_db = 10) {
    Band band(before + static_cast<double>(s.size()) / rate + after);
    band.add(before, s, 0.2F);
    band.noise(0.2F * rms(s), snr_db);
    return band.sound;
}

void lines_up_by_itself() {
    const struct {
        const char *mode, *kind;
        float away_hz, near_hz;
    } all[] = {{"psk31", "", 22, 3},          {"psk63", "", -25, 5},         {"rtty", "ham", 80, 12},
               {"rtty", "reversed", -80, 12}, {"olivia", "8/250", -100, 10}, {"olivia", "32/1000", 100, 10}};
    for (const auto& m : all) {
        Listening l(m.mode, m.kind, 1500);
        l.hear(alone(signal(m.mode, m.kind, "CQ CQ DE Q9XYZ Q9XYZ PSE K", 1500 + m.away_hz), 7, 14), true);
        CHECK(l.reads("CQ CQ DE Q9XYZ Q9XYZ PSE K"));  // from its first letter
        CHECK(l.calls == std::vector<std::string>({"Q9XYZ", "Q9XYZ"}));
        CHECK(wait_for(l.loop, 10'000, [&] { return l.quality.size() >= 2; }));
        CHECK(l.quality.front() == Quality::clear || l.quality.front() == Quality::fair);
        CHECK(l.quality.back() == Quality::none);
        CHECK(!l.marks.empty() && std::fabs(l.marks.back() - 1500 - m.away_hz) <= m.near_hz);
        if (!l.marks.empty()) std::printf("%s %s: %+.1f Hz\n", m.mode, m.kind, l.marks.back() - 1500);
        CHECK(l.marks.size() <= 4);
    }
}

// Somebody loud and then somebody weak on the same place, after a receiver that gave nothing but zeros.
void loud_and_then_weak() {
    for (const auto& [mode, kind] :
         {std::pair("psk31", ""), {"psk63", ""}, {"rtty", "ham"}, {"olivia", "32/1000"}}) {
        const Samples a = signal(mode, kind, "CQ DE Q9XYZ Q9XYZ K", 1500),
                      b = signal(mode, kind, "Q9XYZ DE Q5AAA Q5AAA GOOD EVENING", 1500);
        const double then = 5 + static_cast<double>(a.size()) / rate + 6;
        Band band(then + static_cast<double>(b.size()) / rate + 6);
        band.add(5, a);
        band.add(then, b, 0.01F);
        band.noise(rms(b) * 0.01F, 3);
        std::fill_n(band.sound.begin(), 4 * rate, 0.F);
        Listening l(mode, kind, 1500);
        l.hear(band.sound, true);
        CHECK(l.reads("Q9XYZ K") && l.reads("Q5AAA GOOD EVENING"));
        CHECK(l.text.size() < 70 || !std::printf("%s\n", l.text.c_str()));
    }
}

// What isn't a number, or is far too loud to be sound, doesn't stay in a filter for ever.
void damaged_sound() {
    const std::string cq = "CQ DE Q9XYZ Q9XYZ PSE K";
    for (const auto& [mode, kind] :
         {std::pair("psk31", ""), {"psk63", ""}, {"rtty", "ham"}, {"olivia", "8/250"}}) {
        Band band(3);
        band.noise(0.1F, 10);
        band.sound[rate] = std::nanf("");
        band.sound[rate + 500] = INFINITY;
        band.sound[rate + 900] = -1e30F;
        Listening l(mode, kind, 1500);
        l.hear(band.sound, true);
        l.hear(alone(signal(mode, kind, cq, 1500)));
        CHECK(l.reads(cq) || !std::printf("by %s\n", mode));
    }
}

void follows_the_knob() {
    const std::string first(60, 'A'), second(60, 'B');
    Band band(24);
    band.add(0, signal("psk63", "", "CQ " + first + first, 1000), 0.2F);
    band.add(0, signal("psk63", "", "CQ " + second + second, 2000), 0.2F);
    band.noise(0.1F, 10);
    const std::span<const float> all = band.sound;
    const auto part = [&](size_t from, size_t to) {
        return Samples(all.begin() + static_cast<long>(from * rate),
                       all.begin() + static_cast<long>(to * rate));
    };
    Listening l("psk63", "", 1000);
    l.hear(part(0, 6), true);
    CHECK(l.reads("AAAA"));
    CHECK(wait_for(l.loop, 5000, [&] { return l.signals.size() == 2; }));
    CHECK(l.marks.empty());  // it was right there

    // Turned over quickly, through all that lies between: nothing on the way moves the mark.
    for (float hz = 1010; hz < 2025; hz += 10) l.reader->mark(hz);
    l.hear(part(6, 12));
    CHECK(l.reads("BBBB"));
    if (!CHECK(wait_for(l.loop, 5000, [&] { return !l.marks.empty(); }))) return;
    CHECK_EQ(l.marks.size(), 1u);
    CHECK(std::fabs(l.marks.back() - 2000) <= 5);
    CHECK(l.text.find('\n') != l.text.npos);  // another station, another line
    const std::string rest = l.text.substr(l.text.find('B'));
    CHECK(rest.find('A') == rest.npos);

    // Onto a place where nobody is: it stays there, and nothing more is read.
    l.reader->mark(1500);
    l.hear(part(12, 14));
    CHECK(wait_for(l.loop, 10'000, [&] { return !l.quality.empty() && l.quality.back() == Quality::none; }));
    CHECK(std::fabs(l.marks.back() - 2000) <= 5);
}

void the_squelch() {
    Band band(20);
    band.noise(0.1F, 0);
    Listening on("psk63", "", 1500), off("psk63", "", 1500, false);
    off.hear(band.sound, true);
    CHECK(wait_for(off.loop, 20'000, [&] { return off.text.size() > 40; }));  // noise as letters

    // The other says nothing until somebody sends, or until it's told to.
    on.hear(band.sound, true);
    const std::string cq = "CQ DE Q9XYZ Q9XYZ PSE K";
    on.hear(alone(signal("psk63", "", cq, 1500)));
    CHECK(on.reads(cq));
    CHECK(on.text.size() < cq.size() + 12 || !std::printf("%s\n", on.text.c_str()));
    const size_t before = on.text.size();
    on.reader->squelch(false);
    on.hear(band.sound);
    CHECK(wait_for(on.loop, 20'000, [&] { return on.text.size() > before + 40; }));
    CHECK(off.marks.empty() && on.marks.empty());
    CHECK(on.calls.size() <= 3);
}

// What comes from the receiver while the radio sends is our own signal, or none.
void deaf_while_it_sends() {
    const auto cq = [](const char* who) {
        return alone(signal("psk63", "", std::string("CQ DE ") + who + " " + who + " K", 1500), 2, 3);
    };
    Listening l("psk63", "", 1500);
    l.hear(cq("Q9XYZ"), true);
    CHECK(l.reads("Q9XYZ K"));
    l.on_air = true;
    l.hear(cq("Q7BBB"));
    l.on_air = false;
    l.hear(cq("Q5AAA"));
    CHECK(l.reads("Q5AAA K"));
    CHECK(l.text.find("Q7BBB") == l.text.npos);
}

// Whoever was on the frequency before isn't told on this one, whatever is still being worked on.
void somewhere_else() {
    Listening l("psk63", "", 1500);
    l.hear(alone(signal("psk63", "", "CQ DE Q9XYZ Q9XYZ Q9XYZ K", 1500)), true);
    CHECK(l.reads("DE"));
    l.hear(alone(signal("psk63", "", "CQ DE Q7BBB Q7BBB Q7BBB K", 1500)));
    l.reader->moved();
    const size_t until_now = l.text.size();
    l.hear(alone(signal("psk63", "", "CQ DE Q5AAA K", 1500)));
    CHECK(l.reads("Q5AAA K"));
    CHECK(l.text.substr(until_now).find("Q7BBB") == std::string::npos);
    CHECK_EQ(l.calls.back(), "Q5AAA");
}

// Closed in the middle of a lot of work, it's gone at once.
void closed_at_once() {
    Band band(100);
    band.noise(0.1F, 0);
    for (const auto& [mode, kind] : {std::pair("olivia", "32/1000"), {"psk63", ""}}) {
        Listening l(mode, kind, 1500);
        l.hear(band.sound, true);
        const auto before = std::chrono::steady_clock::now();
        l.reader.reset();
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - before;
        std::printf("%s: %.2f s to its end\n", mode, took.count());
        CHECK(took.count() < 1);
    }
}
}  // namespace

int main() {
    lines_up_by_itself();
    loud_and_then_weak();
    damaged_sound();
    follows_the_knob();
    the_squelch();
    deaf_while_it_sends();
    somewhere_else();
    closed_at_once();
    return checks_failed();
}
