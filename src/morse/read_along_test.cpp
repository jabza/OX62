// What isn't Morse comes first: nothing may show on it. All sounds are made here, the same ones on every run.
//   read_along_test narrow.bin
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "../common/morse.hpp"
#include "check.hpp"
#include "read_along_thread.hpp"

using namespace ox::morse;
namespace {
using Sound = std::vector<float>;
std::mt19937 dice(62);
std::string weights;
constexpr float pi = static_cast<float>(M_PI);

float between(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(dice);
}
int one_of(std::initializer_list<int> v) {
    return v.begin()[std::uniform_int_distribution<size_t>(0, v.size() - 1)(dice)];
}

// Power 1 in 2500 Hz, as strengths are given for Morse.
Sound noise(float seconds) {
    std::normal_distribution<float> one(0, std::sqrt(2000 / 2500.f));
    Sound s(static_cast<size_t>(seconds * rate));
    for (float& x : s) x = one(dice);
    return s;
}
float loud(float db) {
    return std::sqrt(2 * std::pow(10.f, db / 10));
}
// The receiver's filter, 500 Hz around 700.
Sound received(const Sound& in) {
    constexpr int half = 60;
    std::array<float, 2 * half + 1> f;
    for (int i = -half; i <= half; ++i) {
        const float t = static_cast<float>(i) / rate, low = 2 * 250 * t;
        const float sinc = i ? std::sin(pi * low) / (pi * low) : 1;
        f[static_cast<size_t>(i + half)] = 2 * 500.f / rate * sinc * std::cos(2 * pi * 700 * t) *
                                           (0.54f + 0.46f * std::cos(pi * static_cast<float>(i) / half));
    }
    Sound out(in.size());
    for (size_t i = 0; i < in.size(); ++i)
        for (size_t k = 0; k < f.size() && k <= i; ++k) out[i] += f[k] * in[i - k];
    return out;
}

// A tone whose strength and pitch are given for every moment, without steps that click.
void add_tone(Sound& to, float level, const std::function<float(float)>& on,
              const std::function<float(float)>& hz) {
    float turn = between(0, 6), a = 0, f = hz(0);
    for (size_t i = 0; i < to.size(); ++i) {
        const float t = static_cast<float>(i) / rate;
        a += 0.08f * (on(t) - a);
        f += 0.1f * (hz(t) - f);
        turn = std::fmod(turn + 2 * pi * f / rate, 2 * pi);
        to[i] += level * a * std::sin(turn);
    }
}
constexpr auto always = [](float) { return 1.f; };

// Values that hold for so long each.
std::function<float(float)> steps(std::vector<float> v, float each_s) {
    return [v = std::move(v), each_s](float t) {
        return v[std::min(v.size() - 1, static_cast<size_t>(t / each_s))];
    };
}

struct Named {
    std::string name;
    Sound sound;
};
constexpr float garbage_s = 25;

std::vector<Named> not_morse() {
    std::vector<Named> all;
    const auto put = [&](const std::string& name, const Sound& s) { all.push_back({name, received(s)}); };

    for (int i = 0; i < 3; ++i) put("noise", noise(garbage_s));

    Sound s = noise(garbage_s);
    for (int i = 0; i < 160; ++i) {  // lightning
        const auto at = static_cast<size_t>(between(0, garbage_s - 1) * rate);
        const float size = between(3, 25), length = between(20, 600);
        for (size_t k = 0; k < 2000; ++k)
            s[at + k] += size * std::exp(-static_cast<float>(k) / length) * between(-1, 1);
    }
    put("static", s);

    s = noise(garbage_s);
    for (float t = 0; t < garbage_s - 1; t += between(0.3f, 1.5f))  // a thermostat
        for (int k = 0, n = one_of({5, 20, 50}); k < n; ++k)
            s[static_cast<size_t>((t + 0.01f * static_cast<float>(k)) * rate)] += 60;
    put("clicks", s);

    s = noise(garbage_s);
    for (float hz = 300; hz < 1200; hz += 50) add_tone(s, between(1, 6), always, [hz](float) { return hz; });
    put("hum", s);

    s = noise(garbage_s);
    add_tone(s, loud(10), always, [](float t) { return 640 + t; });
    add_tone(s, loud(3), always, [](float t) { return 800 + 2 * std::sin(t); });
    put("carriers", s);

    std::vector<float> v;
    s = noise(garbage_s);  // somebody tunes up
    for (int i = 0; i < 40; ++i) v.push_back(static_cast<float>(one_of({0, 1})));
    add_tone(s, loud(15), steps(v, 1.1f), [](float) { return 700.f; });
    put("a carrier now and then", s);

    for (const auto& [shift, baud, middle] : {std::array{170.f, 45.45f, 700.f},
                                              {170.f, 45.45f, 615.f},
                                              {85.f, 50.f, 700.f},
                                              {425.f, 50.f, 700.f},
                                              {450.f, 50.f, 925.f},
                                              {850.f, 75.f, 1125.f}}) {
        v.clear();
        while (static_cast<float>(v.size()) < garbage_s * baud * 2) {  // half bits
            v.insert(v.end(), 2, -1.f);
            for (int k = 0; k < 5; ++k) v.insert(v.end(), 2, static_cast<float>(one_of({-1, 1})));
            v.insert(v.end(), 3, 1.f);
        }
        s = noise(garbage_s);
        const auto bits = steps(v, 0.5f / baud);
        add_tone(s, loud(10), always,
                 [&, shift = shift, middle = middle](float t) { return middle + shift / 2 * bits(t); });
        put("RTTY " + std::to_string(static_cast<int>(shift)) + " around " +
                std::to_string(static_cast<int>(middle)),
            s);
    }

    for (const bool text : {false, true}) {  // PSK31: the tone turns over, and its strength follows
        v.assign(1, 1.f);
        while (static_cast<float>(v.size()) < garbage_s * 31.25f + 2)
            v.push_back(text && one_of({0, 1, 1}) ? v.back() : -v.back());
        s = noise(garbage_s);
        for (size_t i = 0; i < s.size(); ++i) {
            const float t = static_cast<float>(i) / rate * 31.25f, part = t - std::floor(t);
            const float a = v[static_cast<size_t>(t)], b = v[static_cast<size_t>(t) + 1];
            s[i] += loud(10) * (a == b ? a : a * std::cos(pi * part)) *
                    std::sin(2 * pi * 700 * static_cast<float>(i) / rate);
        }
        put(text ? "PSK31" : "PSK31 idle", s);
    }

    // FT8, FT4, and other data whose tone jumps.
    for (const auto& [tones, each_s, step_hz, from_hz] : {std::array{8.f, 0.16f, 6.25f, 680.f},
                                                          {4.f, 0.048f, 20.83f, 660.f},
                                                          {16.f, 0.064f, 15.6f, 580.f},
                                                          {8.f, 0.032f, 31.25f, 590.f},
                                                          {2.f, 0.09f, 150.f, 625.f},
                                                          {5.f, 0.1f, 90.f, 520.f},
                                                          {5.f, 0.25f, 90.f, 520.f},
                                                          {3.f, 0.4f, 60.f, 640.f}}) {
        v.clear();
        while (static_cast<float>(v.size()) * each_s < garbage_s + 1)
            v.push_back(from_hz + step_hz * static_cast<float>(std::uniform_int_distribution<int>(
                                                0, static_cast<int>(tones) - 1)(dice)));
        s = noise(garbage_s);
        add_tone(s, loud(10),
                 tones == 8 && each_s > 0.1f ? [](float t) { return std::fmod(t, 15.f) < 12.6f ? 1.f : 0.f; }
                                             : std::function<float(float)>(always),
                 steps(v, each_s));
        put(std::to_string(static_cast<int>(tones)) + " tones, " +
                std::to_string(static_cast<int>(each_s * 1000)) + " ms each",
            s);
    }

    s = noise(garbage_s);  // the seconds of a time station
    add_tone(
        s, loud(20), [](float t) { return std::fmod(t, 1.f) < 0.1f ? 1.f : 0.f; },
        [](float) { return 700.f; });
    put("ticks", s);

    for (int i = 0; i < 2; ++i) {  // a voice: a buzz whose pitch and vowels wander, in syllables
        std::vector<float> syllable, pitch, vowel;
        for (int k = 0; k < 250; ++k) {
            syllable.push_back(one_of({0, 1, 1, 1}) ? between(0.2f, 1) : 0);
            pitch.push_back(between(95, 170));
            vowel.push_back(between(350, 1100));
        }
        const auto strength = steps(syllable, 0.17f), at = steps(vowel, 0.17f), hz = steps(pitch, 0.4f);
        s = noise(garbage_s);
        for (int k = 2; k < 12; ++k)
            add_tone(
                s, loud(12),
                [&, k](float t) {
                    return strength(t) * std::exp(-std::fabs(static_cast<float>(k) * hz(t) - at(t)) / 120);
                },
                [&, k](float t) { return static_cast<float>(k) * hz(t); });
        put("voice", s);
    }
    return all;
}

float add_morse(Sound& to, const std::string& text, float wpm, float db, float from_s = 1, float hz = 700) {
    std::vector<std::pair<float, float>> marks;
    float t = from_s;
    for (const auto& step : ox::morse_steps(text, wpm)) {
        const float down = static_cast<float>(step.down.count()) / 1e6f;
        marks.push_back({t, t + down});
        t += down + static_cast<float>(step.up.count()) / 1e6f;
    }
    size_t k = 0;
    add_tone(
        to, loud(db),
        [&](float now) {
            while (k < marks.size() && now >= marks[k].second) ++k;
            return k < marks.size() && now >= marks[k].first ? 1.f : 0.f;
        },
        [hz](float) { return hz; });
    return marks.back().second;
}

// The class as the service will use it, 20 ms at a time.
struct Box {
    ReadAlong along{deepcw_reader(weights)};
    double now = 0, came = -1, went = -1;

    Box() { along.tone(700); }
    void hear(const Sound& s) {
        for (size_t i = 0; i < s.size(); i += 80) {
            const size_t n = std::min<size_t>(80, s.size() - i);
            along.hear({&s[i], n});
            now += static_cast<double>(n) / rate;
            if (along.due()) along.work();
            if (along.reading().live && came < 0) came = now;
            if (!along.reading().live && came >= 0 && went < 0) went = now;
        }
    }
    std::string text() const {
        std::string all;
        for (const Line& l : along.reading().lines) all += (all.empty() ? "" : "|") + l.text;
        return all;
    }
};

void nothing_shows_without_morse() {
    for (const Named& n : not_morse()) {
        Box box;
        box.hear(n.sound);
        if (!CHECK(box.came < 0))
            std::fprintf(stderr, "  %s: \"%s\" after %.1f s, the last proof has %d letters that fit %.2f\n",
                         n.name.c_str(), box.text().c_str(), box.came, box.along.proof().letters,
                         box.along.proof().fits);
    }
}

constexpr const char* call_text = "CQ CQ DE N0CALL N0CALL K";

void morse_shows() {
    for (const float db : {10.f, 0.f, -3.f}) {
        Sound s = noise(25);
        add_morse(s, call_text, 18, db);
        Box box;
        box.hear(received(s));
        CHECK_EQ(box.text(), call_text);
        CHECK(box.came > 0 && box.came < 1 + 4);
        CHECK(std::abs(box.along.reading().wpm - 18) <= 1);
        CHECK(std::fabs(box.along.reading().hz - 700) < 8);
        CHECK_EQ(box.along.reading().lines.size(), 1u);
        for (const Line& l : box.along.reading().lines) {
            CHECK_EQ(l.sure, l.text.size());
            CHECK_EQ(l.calls.size(), 2u);
            for (const Call& c : l.calls) CHECK(c.certain && l.text.substr(c.start, c.length) == "N0CALL");
        }
    }
}

// Somebody answers in a hurry, and that is all there is.
void a_single_callsign_shows() {
    Sound s = noise(8);
    add_morse(s, "N0CALL", 30, 6);
    Box box;
    box.hear(received(s));
    CHECK(box.came > 0);
    CHECK_EQ(box.text(), "N0CALL");
}

// The one at the tone of KEY is read, not a louder one beside.
void the_one_tuned_in_is_read() {
    Sound s = noise(20);
    add_morse(s, call_text, 20, 6);
    add_morse(s, "TEST TEST THIS IS SOMEBODY ELSE TEST TEST", 25, 14, 0.5f, 880);
    Box box;
    box.hear(received(s));
    CHECK_EQ(box.text(), call_text);
}

void lines_and_the_end() {
    Sound s = noise(58);
    const float first = add_morse(s, "HOW COPY? K", 20, 10);
    const float second = add_morse(s, "ALL FINE HERE", 25, 6, first + 6, 715);
    add_morse(s, "TU", 20, 10, second + 8);  // would be too short to begin with
    s = received(s);
    Box box;
    std::vector<std::string> was;
    size_t unsure = 0;
    for (size_t i = 0; i < s.size(); i += rate / 2) {
        box.hear({s.begin() + static_cast<long>(i),
                  s.begin() + static_cast<long>(std::min(s.size(), i + rate / 2))});
        const auto& lines = box.along.reading().lines;
        // What is sure stays.
        for (size_t k = 0; k < std::min(was.size(), lines.size()); ++k)
            CHECK(lines[k].text.starts_with(was[k]));
        if (!lines.empty()) was.clear();
        for (const Line& l : lines) {
            CHECK(l.sure <= l.text.size());
            was.push_back(l.text.substr(0, l.sure));
            unsure += l.sure < l.text.size();
        }
        if (box.went < 0 && box.now > 36) CHECK_EQ(box.text(), "HOW COPY? K|ALL FINE HERE|TU");
    }
    CHECK(unsure > 0);
    CHECK(was == std::vector<std::string>({"HOW COPY? K", "ALL FINE HERE", "TU"}));
    CHECK(box.went > 46 && box.went < 57);  // 20 s after the last letter
}

// Data takes the frequency over from somebody who keyed.
void the_box_goes_when_something_else_comes() {
    Sound s = noise(55);
    const float end = add_morse(s, call_text, 20, 10);
    std::vector<float> bits;
    for (int i = 0; i < 2600; ++i) bits.push_back(static_cast<float>(one_of({-1, 1})));
    const auto bit = steps(bits, 0.022f);
    add_tone(
        s, loud(10), [end](float t) { return t > end + 3 ? 1.f : 0.f; },
        [&](float t) { return 700 + 85 * bit(t); });
    Box box;
    box.hear(received(s));
    CHECK(box.came > 0);
    CHECK(box.went > 0 && box.went < end + 40);
}

void the_dial_moves_and_the_radio_sends() {
    Sound s = noise(20);
    add_morse(s, call_text, 18, 10, 0.2f);
    s = received(s);
    const Sound first(s.begin(), s.begin() + 8 * rate), rest(s.begin() + 8 * rate, s.end());
    Box moved, sent;
    moved.hear(first);
    CHECK(moved.along.reading().live);
    moved.along.moved();
    CHECK(!moved.along.reading().live);
    CHECK(moved.along.reading().lines.empty());
    moved.hear(rest);
    CHECK(moved.along.reading().live);
    CHECK(moved.text().ends_with("CALL K"));
    CHECK(moved.text().find("CQ") == std::string::npos);

    sent.hear(first);
    sent.along.sending(true);
    CHECK(sent.along.reading().live);
    CHECK(sent.text().starts_with("CQ CQ DE N0"));
    Sound own = noise(5);
    add_morse(own, "THIS IS WHAT WE SEND", 25, 30, 0.1f);
    sent.hear(own);
    CHECK(sent.along.reading().live);
    CHECK(sent.text().find("SEND") == std::string::npos);
    sent.along.sending(false);
    sent.hear(rest);
    CHECK(sent.text().starts_with("CQ CQ DE N0"));
    CHECK(sent.text().ends_with("CALL K"));
}

// Whoever answers begins a line of their own, however soon.
void an_answer_to_you() {
    Sound theirs = noise(16), answer = noise(18);
    add_morse(theirs, "N0CALL DE DL0CALL UR 599 TU 73", 30, 10, 0.2f);
    add_morse(answer, "OK0CALL OK0CALL", 24, 10, 0.5f);
    Box box;
    box.hear(received(theirs));
    box.along.sending(true);
    box.hear(noise(6));
    box.along.sending(false);
    box.hear(received(answer));
    CHECK_EQ(box.text(), "N0CALL DE DL0CALL UR 599 TU 73|OK0CALL OK0CALL");
    const auto& from = box.along.reading().from;
    CHECK(from && from->call == "OK0CALL" && from->certain && from->how == Sender::How::alone);
}

void callsigns_are_found() {
    const auto found = [](std::string_view text) {
        std::string all;
        for (const Call& c : calls_in({text}))
            all += std::string(text.substr(c.start, c.length)) + (c.certain ? "! " : " ");
        return all;
    };
    CHECK_EQ(found("CQ DE N0CALL N0CALL/P K"), "N0CALL! N0CALL/P ");
    CHECK_EQ(found("F/N0CALL/QRP DE 2E0XXXX"), "F/N0CALL/QRP 2E0XXXX! ");
    CHECK_EQ(found("5NN TU 73 UR RST 599 IO91WM QTH 3W PSE K"), "");
    CHECK_EQ(found(""), "");
}

void nobody_waits_for_the_thread() {
    Sound s = noise(15);
    add_morse(s, call_text, 22, 10, 0.2f);
    s = received(s);
    std::atomic<int> changes = 0;
    ReadAlongThread along(deepcw_reader(weights), [&] { ++changes; });
    along.tone(700);
    // Over and over: at first ten times as fast as the radio would bring it, then slower, for a busy
    // computer.
    size_t at = 0;
    const auto until = [&](const std::function<bool()>& so) {
        for (int pass = 0; pass < 10; ++pass)
            for (size_t i = 0; i < s.size() / 80; ++i, at = (at + 80) % (s.size() / 80 * 80)) {
                if (so()) return true;
                along.hear({&s[at], 80});
                std::this_thread::sleep_for(std::chrono::milliseconds(std::min(20, 2 << pass)));
            }
        return false;
    };
    const auto live = [&] { return along.reading().live; };
    CHECK(until(live));
    CHECK(changes > 0);
    CHECK(until([&] {
        return along.reading().lines.size() &&
               along.reading().lines[0].text.find("N0CALL K") != std::string::npos;
    }));
    along.moved();
    CHECK(!live());
    CHECK(until(live));
    // What comes too fast is left out, and nobody waits.
    const auto began = std::chrono::steady_clock::now();
    for (int k = 0; k < 10; ++k) along.hear(s);
    CHECK(std::chrono::steady_clock::now() - began < std::chrono::seconds(1));
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    weights = argv[1];
    nothing_shows_without_morse();
    morse_shows();
    a_single_callsign_shows();
    the_one_tuned_in_is_read();
    lines_and_the_end();
    the_box_goes_when_something_else_comes();
    the_dial_moves_and_the_radio_sends();
    an_answer_to_you();
    callsigns_are_found();
    nobody_waits_for_the_thread();
    return checks_failed();
}
