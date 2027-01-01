// Your own key, read from the tone the chip makes for it, and where a station's tone is. The sounds are made
// here.
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "check.hpp"
#include "common/morse.hpp"
#include "morse/notes.hpp"
#include "morse/own_key.hpp"
#include "morse/pitch.hpp"

using namespace ox;
using namespace ox::morse;
namespace {
using Sound = std::vector<float>;
std::mt19937 dice(6200);

// As the chip gives it: one tone, and nothing at all between two marks. dbfs is its power against 1.
void key(Sound& to, const std::string& text, double wpm, float dbfs, float hz = 600, double dash = 3,
         double uneven = 0) {
    const float level = std::sqrt(2 * std::pow(10.f, dbfs / 10));
    std::normal_distribution<double> hand(1, uneven);
    size_t n = to.size();
    for (const MorseStep& s : morse_steps(text, wpm, dash)) {
        const auto samples = [&](std::chrono::microseconds t) {
            return static_cast<size_t>(static_cast<double>(t.count()) * rate / 1e6 *
                                       std::max(0.4, uneven ? hand(dice) : 1.0));
        };
        for (size_t i = samples(s.down); i-- > 0; ++n)
            to.push_back(level *
                         std::sin(2 * static_cast<float>(M_PI) * hz * static_cast<float>(n % rate) / rate));
        const size_t up = samples(s.up);
        to.insert(to.end(), up, 0.f);
        n += up;
    }
}
void silence(Sound& to, double s) {
    to.insert(to.end(), static_cast<size_t>(s * rate), 0.f);
}
void band(Sound& to, double s, float dbfs) {
    std::normal_distribution<float> noise(0, std::pow(10.f, dbfs / 20));
    for (auto n = static_cast<size_t>(s * rate); n-- > 0;) to.push_back(noise(dice));
}

struct Heard {
    std::string text;
    OwnKey key{[this](const std::string& letter) { text += letter; }};
    explicit Heard(int volume, double wpm = 18, float hz = 600) {
        key.tone(hz, volume);
        key.expect(wpm);
    }
    void hear(const Sound& s) {
        for (size_t at = 0; at < s.size(); at += 80)
            key.hear(std::span(s).subspan(at, std::min<size_t>(80, s.size() - at)));
    }
};

// The levels that OpenX6X00 measured: volume 63 (40 of the chip's 63) is -66 dBFS, volume 10 is -92.
void every_volume() {
    for (const int volume : {10, 30, 63, 100})
        for (const float off : {-6.f, 0.f, 10.f}) {
            Heard h(volume);
            h.key.on(true);
            Sound s;
            key(s, "PARIS 5NN/P", 18, -96.8f + 0.77f * static_cast<float>(volume * 63 / 100) + off);
            silence(s, 2);
            h.hear(s);
            if (!CHECK_EQ(h.text, "PARIS 5NN/P ")) std::fprintf(stderr, "  volume %d, %g dB\n", volume, off);
        }
}

void every_speed() {
    for (const double wpm : {8.0, 12.0, 15.0, 20.0, 28.0, 40.0}) {
        Heard h(40, wpm);
        h.key.on(true);
        Sound s;
        key(s, "CQ DE Q0ABC TEST 73", wpm, -77);
        silence(s, 2);
        h.hear(s);
        CHECK_EQ(h.text, "CQ DE Q0ABC TEST 73 ");
        CHECK(std::fabs(h.key.wpm() / wpm - 1) < 0.1);
    }
}

// Somebody who keys slower or faster than KEY says: only the first letters can come out wrong.
void learns_the_speed() {
    for (const double wpm : {10.0, 30.0}) {
        Heard h(40, 18);
        h.key.on(true);
        Sound s;
        key(s, "PARIS PARIS PARIS", wpm, -77);
        silence(s, 2);
        h.hear(s);
        CHECK(h.text.ends_with("PARIS PARIS "));
    }
}

void a_hand_isnt_even() {
    int wrong = 0;
    for (int i = 0; i < 10; ++i) {
        Heard h(40);
        h.key.on(true);
        Sound s;
        key(s, "PARIS PARIS", 18, -77, 600, 3.4, 0.1);
        silence(s, 2);
        h.hear(s);
        wrong += h.text != "PARIS PARIS ";
    }
    CHECK(wrong <= 1);
}

// Signs on their own, and what is none.
void other_signs() {
    Heard h(40);
    h.key.on(true);
    Sound s;
    key(s, "<AR>", 18, -77);
    silence(s, 1);
    key(s, "HI", 18, -77);  // six dots without a rest between the letters would be none
    silence(s, 1);
    h.hear(s);
    CHECK_EQ(h.text, "<AR> HI ");

    Heard dots(40);
    dots.key.on(true);
    Sound nine;
    for (int i = 0; i < 9; ++i)
        key(nine, "E", 18, -77), nine.resize(nine.size() - static_cast<size_t>(0.1333 * rate));
    silence(nine, 1);
    dots.hear(nine);
    CHECK_EQ(dots.text, "<?> ");
}

// Twenty seconds of a band first, and Radio says it 200 ms late: nothing of the first letters is lost.
void after_the_band() {
    for (const float noise : {-70.f, -40.f}) {
        Heard h(30);
        Sound before;
        band(before, 20, noise);
        h.hear(before);
        CHECK_EQ(h.text, "");
        Sound s;
        key(s, "CQ", 18, -96.8f + 0.77f * 18);
        h.hear(Sound(s.begin(), s.begin() + rate / 5));
        h.key.on(true);
        h.hear(Sound(s.begin() + rate / 5, s.end()));
        // The chip lets the receiver in again.
        Sound after;
        band(after, 1.5, noise);
        h.hear(after);
        h.key.on(false);
        CHECK_EQ(h.text, "CQ ");
    }
}

// Nor does a loud band just before it make the first dash a dot, also faster than what KEY says.
void begins_with_a_dash() {
    for (const float noise : {-40.f, -20.f}) {
        for (const char* text : {"MM ", "KT ", "QO "}) {
            Heard h(30, 18);
            h.key.on(true);
            Sound s;
            band(s, 1, noise);
            key(s, text, 25, -96.8f + 0.77f * 18);
            band(s, 1, noise);
            h.hear(s);
            if (!CHECK_EQ(h.text, text)) std::fprintf(stderr, "  after a band at %g\n", noise);
        }
    }
}

// A sound card adds a bit to every sample, here thirty times the tone.
void not_around_zero() {
    Heard h(30);
    h.key.on(true);
    Sound s;
    silence(s, 0.5);
    key(s, "CQ K ", 18, -96.8f + 0.77f * 18);
    silence(s, 1);
    for (float& x : s) x += 0.003f;
    h.hear(s);
    CHECK_EQ(h.text, "CQ K ");
}

// The band itself, also with a loud station at the very tone of the key, is never taken for the key.
void not_the_band() {
    Heard h(30);
    h.key.on(true);
    Sound s;
    band(s, 10, -60);
    key(s, "CQ CQ", 18, -40);
    band(s, 5, -75);
    h.hear(s);
    h.key.on(false);
    CHECK_EQ(h.text, "");
}

void ends_with_the_letter() {
    Heard h(40);
    h.key.on(true);
    Sound s;
    key(s, "R", 18, -77);
    s.resize(s.size() - static_cast<size_t>(0.19 * rate));  // the key has just gone up
    h.hear(s);
    CHECK_EQ(h.text, "");
    h.key.on(false);
    CHECK_EQ(h.text, "R ");
    h.key.on(true);
    h.hear(s);
    h.key.drop();
    CHECK_EQ(h.text, "R ");
}

// The notes of a lesson, read by the same ears: right letters, the right speed, no click, and never too loud.
void lesson_notes() {
    for (const double wpm : {10.0, 25.0, 50.0}) {
        const Sound s = notes("KMR 5", wpm, 700, 100, rate);
        float top = 0;
        for (size_t i = 0; i < static_cast<size_t>(notes_begin_s * rate); ++i) CHECK(s[i] == 0);
        for (const float x : s) top = std::max(top, std::fabs(x));
        CHECK(top <= 0.51f && top > 0.45f);
        Heard h(40, wpm, 700);
        Sound quiet = s;
        for (float& x : quiet) x *= std::pow(10.f, (-77 + 9) / 20.f);
        silence(quiet, 2);
        h.key.on(true);
        h.hear(quiet);
        CHECK_EQ(h.text, "KMR 5 ");
    }
    CHECK(notes("K", 15, 700, 0, 4000)[2000] == 0);  // tone volume 0 is silence
    const Sound loud = notes("T", 15, 700, 100, 4000), less = notes("T", 15, 700, 50, 4000);
    CHECK(*std::max_element(loud.begin(), loud.end()) > 5 * *std::max_element(less.begin(), less.end()));
}

// ---- Where their tone is

Sound station(float hz, double s, float over_noise_db) {
    Sound all;
    band(all, s, -40);
    Sound tone;
    while (tone.size() < all.size()) key(tone, "CQ CQ DE Q0ABC ", 20, -40 + over_noise_db, hz);
    for (size_t i = 0; i < all.size(); ++i) all[i] += tone[i];
    return all;
}

void tone_of_a_station() {
    for (const float hz : {463.f, 600.f, 788.f}) {
        const Sound s = station(hz, 6, 3);
        Finder finder;
        Pitch pitch;
        finder.tone(600);
        std::vector<float> seen;
        int looks = 0;
        for (size_t at = 0; at + 80 <= s.size(); at += 80) {
            const auto piece = std::span(s).subspan(at, 80);
            finder.hear(piece);
            if (pitch.hear(piece, finder.who())) ++looks;
            if (at > 4 * rate && pitch.hz() > 0) seen.push_back(pitch.hz());
        }
        CHECK(looks > 12);  // at least five a second since somebody was found
        if (!CHECK(seen.size() > 50)) continue;
        std::sort(seen.begin(), seen.end());
        if (!CHECK(std::fabs(seen[seen.size() / 2] - hz) < 4))
            std::fprintf(stderr, "  %g for %g\n", seen[seen.size() / 2], hz);
    }
}

// The dial goes 100 Hz up: the bars show it at once, and not only when the finder has found them again.
void goes_along_with_the_dial() {
    const Sound before = station(500, 6, 6), after = station(600, 1, 6);
    Finder finder;
    Pitch pitch;
    finder.tone(600);
    for (size_t at = 0; at + 80 <= before.size(); at += 80) {
        finder.hear(std::span(before).subspan(at, 80));
        pitch.hear(std::span(before).subspan(at, 80), finder.who());
    }
    pitch.moved(100);
    CHECK(pitch.hz() == 0 || std::fabs(pitch.hz() - 600) < 30);
    bool found = false;
    for (size_t at = 0; at + 80 <= after.size(); at += 80) {
        pitch.hear(std::span(after).subspan(at, 80), {});  // the finder begins anew
        found |= at < rate / 2 && std::fabs(pitch.hz() - 600) < 8;
    }
    CHECK(found);
    pitch.moved(1000);
    CHECK_EQ(pitch.hz(), 0.f);
}

// A receiver's gain goes down with each mark of a loud station and comes back after it. Then the noise comes
// and goes at every tone, but nobody keys at the wanted one.
Sound loud_station(float hz, float over_noise_db) {
    Sound all;
    band(all, 20, -60);
    const float level = std::sqrt(2 * std::pow(10.f, (over_noise_db - 60) / 10));
    float mark = 0, peak = 0;  // of 5 ms: no transmitter clicks
    size_t at = 0;
    for (const MorseStep& s : morse_steps("CQ CQ DE Q0ABC Q0ABC K CQ CQ DE Q0ABC Q0ABC K", 20)) {
        const size_t down = at + static_cast<size_t>(s.down.count() * rate / 1'000'000);
        const size_t up = down + static_cast<size_t>(s.up.count() * rate / 1'000'000);
        for (; at < std::min(up, all.size()); ++at) {
            mark += 0.05f * (static_cast<float>(at < down) - mark);
            const double turn = 2 * M_PI * hz * static_cast<double>(at) / rate;
            all[at] += level * mark * static_cast<float>(std::sin(turn));
            peak = std::max(std::fabs(all[at]), 0.995f * peak);
            all[at] *= 0.3f / peak;
        }
    }
    all.resize(at);
    return all;
}

void a_loud_station_beside_it() {
    for (const float hz : {400.f, 500.f, 800.f}) {
        const Sound s = loud_station(hz, 35);
        Finder finder;
        Pitch pitch;
        finder.tone(600);
        int looks = 0, right = 0, wrong = 0, found = 0, asked = 0;
        for (size_t at = 0; at + 80 <= s.size(); at += 80) {
            const auto piece = std::span(s).subspan(at, 80);
            finder.hear(piece);
            if (at > size_t{5} * rate) found += std::fabs(finder.hz() - hz) < 10, ++asked;
            if (!pitch.hear(piece, finder.who())) continue;
            ++looks;
            if (pitch.hz() > 0) ++(std::fabs(pitch.hz() - hz) < 15 ? right : wrong);
        }
        CHECK(asked > 500);
        CHECK_EQ(found, asked);
        if (!CHECK(right > looks / 2 && wrong <= looks / 20))
            std::fprintf(stderr, "  %g Hz: right %d, wrong %d of %d\n", hz, right, wrong, looks);
    }
}

void no_tone_in_noise() {
    Sound s;
    band(s, 30, -40);
    Finder finder;
    Pitch pitch;
    int shown = 0;
    for (size_t at = 0; at + 80 <= s.size(); at += 80) {
        finder.hear(std::span(s).subspan(at, 80));
        pitch.hear(std::span(s).subspan(at, 80), finder.who());
        shown += pitch.hz() > 0;
    }
    CHECK_EQ(shown, 0);
}
}  // namespace

int main() {
    every_volume();
    every_speed();
    learns_the_speed();
    a_hand_isnt_even();
    other_signs();
    after_the_band();
    begins_with_a_dash();
    not_around_zero();
    not_the_band();
    ends_with_the_letter();
    lesson_notes();
    tone_of_a_station();
    goes_along_with_the_dial();
    a_loud_station_beside_it();
    no_tone_in_noise();
    return checks_failed();
}
