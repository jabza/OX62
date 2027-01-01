// JS8 there and back: what the sender makes is what the reader reads, at all four speeds, and all four at the
// same time.
#include <cmath>
#include <map>

#include "check.hpp"
#include "digital/turns/js8_reader.hpp"
#include "digital/turns/js8_sender.hpp"
#include "digital/turns/js8_speeds.hpp"
#include "digital/turns/js8_text.hpp"
#include "until.hpp"

using namespace ox::digital;
using ox::Loop, ox::wait_for;

namespace {
constexpr double day = 20'820 * 86400.0;

struct Bench {
    Loop loop;
    Clock clock;
    std::vector<Row> rows;
    std::vector<Effort> efforts;
    int reading = 0;
    std::unique_ptr<Reader> reader;

    Bench() {
        reader = js8_reader(start(""));
        wait_for(loop, 10);
    }
    Start start(const std::string& kind) {
        Finds f;
        f.row = [this](const Row& r) { rows.push_back(r); };
        f.effort = [this](const Effort& e) { efforts.push_back(e); };
        f.reading = [this](bool on) { reading += on ? 1 : -1; };
        return {loop, clock, kind, {call, "IO91WM", ""}, 1500, false, f};
    }
    std::string call = "Q0ABC";
    std::vector<Wave> make(const std::string& kind, const std::string& text, std::string* why = nullptr) {
        const auto sender = js8_sender(start(kind));
        std::vector<Wave> waves;
        bool answered = false;
        sender->make(
            {text, ""},
            [&](std::vector<Wave> w) {
                waves = std::move(w);
                answered = true;
            },
            [&](const std::string& no) {
                if (why) *why = no;
                answered = true;
            });
        CHECK(wait_for(loop, 5000, [&] { return answered; }));
        return waves;
    }
    // Every quarter of a second of it, then a moment for the answers to come.
    void hear(const std::vector<float>& sound, double from_s = 0) {
        for (size_t at = 0; at < sound.size(); at += 3000) {
            reader->hear({day + from_s + static_cast<double>(at) / rate, at == 0,
                          std::span(sound).subspan(at, std::min<size_t>(3000, sound.size() - at))});
        }
    }
    bool done() {
        return wait_for(loop, 40'000, [&] { return !efforts.empty() && !reading; });
    }
    // The texts of one speed, one behind the other as they were sent.
    std::string text(const std::string& speed) {
        std::map<double, std::string> turns;
        for (const Row& r : rows)
            if (r.speed == speed) turns[r.time] += r.text;
        std::string all;
        for (const auto& [time, words] : turns) all += words;
        return all;
    }
};

// With some noise, so that nobody reads perfect silence.
std::vector<float> noise(double s) {
    std::vector<float> n(static_cast<size_t>(s * rate));
    unsigned seed = 7;
    for (float& v : n) {
        seed = seed * 1'103'515'245 + 12345;
        v = (static_cast<float>(seed >> 16 & 0x7fff) / 16384 - 1) * 0.02f;
    }
    return n;
}

void add(std::vector<float>& to, const std::vector<Wave>& waves, const Js8Speed& speed, float level) {
    for (size_t w = 0; w < waves.size(); ++w) {
        const double begins = static_cast<double>(w) * speed.turn_s + speed.starts_s;
        auto at = static_cast<size_t>(begins * rate);
        for (const float v : waves[w].samples)
            if (at < to.size()) to[at++] += v * level;
    }
}

void test_each_speed() {
    for (const Js8Speed& speed : js8_speeds) {
        Bench b;
        const auto waves = b.make(speed.name, "q9xyz hello  there");
        if (!CHECK(waves.size() >= 2 && waves.size() <= 4)) continue;
        for (const Wave& w : waves) {
            CHECK_EQ(w.samples.size(), 79u * static_cast<unsigned>(speed.tone_samples));
            CHECK(std::all_of(w.samples.begin(), w.samples.end(), [](float v) { return std::abs(v) <= 1; }));
        }
        auto sound = noise(static_cast<double>(waves.size()) * speed.turn_s);
        add(sound, waves, speed, 0.05f);
        b.hear(sound);
        CHECK(b.done());
        // Who sends it goes in front by itself.
        CHECK_EQ(b.text(speed.name), "Q0ABC: Q9XYZ HELLO  THERE");
        for (const Row& r : b.rows) {
            if (r.speed != speed.name) continue;
            CHECK(std::abs(r.hz - sent_mark_hz) < speed.spacing_hz());
            CHECK(std::abs(r.late_s) < 0.2);
            CHECK_EQ(r.first, r.time == day);
            CHECK_EQ(r.last, r.time == day + static_cast<double>(waves.size() - 1) * speed.turn_s);
            CHECK(r.sure);
            CHECK(r.reads_low_db > 5);
        }
        // What the sender says that it sends is what comes out.
        std::string said;
        for (const Wave& w : waves) said += w.text;
        CHECK_EQ(said, "Q0ABC: Q9XYZ HELLO  THERE");
        std::printf("%s: %zu turns, %zu looks\n", speed.name, waves.size(), b.efforts.size());
    }
}

void test_kinds_of_messages() {
    Bench b;
    const std::map<std::string, std::string> all = {
        {"CQ CQ CQ IO91", "Q0ABC: @ALLCALL CQ CQ CQ IO91"},
        {"HB IO91", "Q0ABC: @HB HEARTBEAT IO91"},
        {"Q9XYZ SNR -12", "Q0ABC: Q9XYZ SNR -12"},
        {"Q9XYZ SNR?", "Q0ABC: Q9XYZ SNR?"},
        {"Q9XYZ GRID?", "Q0ABC: Q9XYZ GRID?"},
        {"Q9XYZ 73", "Q0ABC: Q9XYZ 73"},
        {"Q9XYZ RR", "Q0ABC: Q9XYZ RR"},
    };
    for (const auto& [text, want] : all) {
        std::string got;
        for (const Wave& w : b.make("normal", text)) got += w.text;
        while (got.ends_with(' ')) got.pop_back();
        CHECK_EQ(got, want);
    }
    // A callsign that needs a frame of its own.
    b.call = "Q0ABC/P";
    const std::map<std::string, std::string> longer = {
        {"Q9XYZ SNR -12", "Q0ABC/P: Q9XYZ SNR -12"},
        {"Q9XYZ HELLO", "Q0ABC/P: Q9XYZ HELLO"},
        {"CQ CQ CQ IO91", "Q0ABC/P: @ALLCALL CQ CQ CQ IO91"},
    };
    for (const auto& [text, want] : longer) {
        std::string got;
        for (const Wave& w : b.make("normal", text)) got += w.text;
        while (got.ends_with(' ')) got.pop_back();
        CHECK_EQ(got, want);
    }
    std::string why;
    CHECK(b.make("normal", "  ", &why).empty());
    CHECK_EQ(why, "There is nothing to send.");
    CHECK(b.make("normal",
                 "GR\xc3\xbc\xc3\x9f"
                 "E",
                 &why)
              .empty());
    CHECK_EQ(why, "JS8 has only the letters A to Z, numbers and ordinary signs.");
    CHECK(b.make("normal", std::string(600, 'X'), &why).empty());
    CHECK_EQ(why, "That is too long for JS8.");
}

void test_all_speeds_at_once() {
    Bench b;
    auto sound = noise(30);
    int hz = 0;
    for (const Js8Speed& speed : js8_speeds) {
        auto waves = b.make(speed.name, "Q9XYZ RR");
        // Each somewhere else: the sender makes all of them at the same place, so they are turned up.
        for (Wave& w : waves)
            for (size_t i = 0; i < w.samples.size(); ++i)
                w.samples[i] *=
                    static_cast<float>(2 * std::cos(2 * M_PI * hz * static_cast<double>(i) / rate));
        add(sound, waves, speed, 0.04f);
        hz += 300;
    }
    b.hear(sound);
    CHECK(b.done());
    for (const Js8Speed& speed : js8_speeds) CHECK(b.text(speed.name).starts_with("Q0ABC: Q9XYZ RR"));

    // Another frequency: what is being read is somebody else's now.
    b.rows.clear();
    b.efforts.clear();
    b.hear(sound, 60);
    b.reader->moved();
    CHECK(b.done());
    CHECK(b.rows.empty());

    // Gone in the middle of the work, quickly.
    b.hear(sound, 120);
    const auto before = std::chrono::steady_clock::now();
    b.reader.reset();
    CHECK(std::chrono::steady_clock::now() - before < std::chrono::milliseconds(1500));
}

void test_hostile_frames() {
    CHECK_EQ(js8_text("", 0), "");
    CHECK_EQ(js8_text("ABC", 7), "");
    CHECK_EQ(js8_text("            ", 7), "");
    const std::string letters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-+";
    unsigned seed = 3;
    for (int i = 0; i < 100'000; ++i) {
        std::string frame(12, '0');
        for (char& c : frame) {
            seed = seed * 1'103'515'245 + 12345;
            c = letters[seed >> 16 & 63];
        }
        const std::string words = js8_text(frame, i & 7);
        for (const char c : words)
            if (c < ' ' || c > '~') return void(CHECK(false));
        CHECK(words.size() < 200);
    }
}
}  // namespace

int main() {
    test_each_speed();
    test_kinds_of_messages();
    test_all_speeds_at_once();
    test_hostile_frames();
    return checks_failed();
}
