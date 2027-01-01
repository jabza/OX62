// Time stations, made by ourselves: is the minute found, and the date, when the clock is out by a known time?
#include <cstdio>
#include <optional>
#include <random>
#include <string>

#include "check.hpp"
#include "digital/pictures/time_ear.hpp"
#include "digital/plain.hpp"
#include "made_time.hpp"

using namespace ox;
using namespace ox::digital;

namespace {
constexpr double noon = 1'798'718'400;  // 31 December 2026, 12:00 UTC

// Hears sound that begins at this time, with a clock that is ahead of UTC by so much. Stops when it's sure.
TimeHeard hear(TimeGroup group, const Samples& sound, double begins, double clock_fast_s,
               bool clock_is_set = true) {
    TimeEar ear(group, clock_is_set);
    in_pieces(sound, begins + clock_fast_s, [&](double time, auto piece) { ear.hear(time, plain(piece)); });
    return ear.heard();
}

void station(const std::string& name, double begins, double s, double snr_db, double clock_fast_s) {
    const TimeGroup group = name == "RWM" ? TimeGroup::rwm : TimeGroup::wwv;
    const TimeHeard h =
        hear(group, carrier_in_noise(sent_time(name, begins, s), snr_db), begins, clock_fast_s);
    std::printf("%s at %+.0f dB, clock %+.2f s: %+.3f after %.0f s, clear %.0f dB\n", name.c_str(), snr_db,
                clock_fast_s, h.ahead_s.value_or(NAN), h.s, h.clear_db.value_or(NAN));
    if (!CHECK(h.ahead_s.has_value())) return;
    CHECK(std::abs(*h.ahead_s + clock_fast_s) < 0.012);
    CHECK_EQ(h.name, name);
    CHECK(!h.other_minute);
}

void minutes() {
    station("RWM", noon + 11 * 60 + 17, 200, -10, 1.3);
    station("RWM", noon + 51 * 60 + 3, 200, 0, -21.4);
    // So strong that much less than a whole pulse is loud enough.
    station("RWM", noon + 11 * 60 + 17, 200, 30, 1.3);
    station("RWM", noon + 21 * 60 + 3, 200, 30, 1.3);
    station("WWV", noon + 21 * 60 + 3, 200, 40, 1.3);
    station("BPM", noon + 16 * 60 + 40, 200, 12, 0.25);
    station("WWV", noon + 20 * 60 + 5, 200, 9, -0.7);
    station("WWVH", noon + 20 * 60 + 5, 200, 12, 0.0);
    // Its pulses are longer up to minute 20 and shorter from there on: it begins anew, and finds it later.
    station("RWM", noon + 18 * 60 + 55, 230, 3, 4.0);
}

// Its marks come every minute, but only its code can say which. Our clock is an hour and a bit out, at the
// end of a year.
void codes() {
    const double begins = noon + 12 * 3600 - 130;
    const Samples s = carrier_in_noise(sent_time("WWV", begins, 420), 25);
    for (const bool set : {true, false}) {
        const TimeHeard h = hear(TimeGroup::wwv, s, begins, -3725.5, set);
        if (!CHECK(h.ahead_s.has_value())) continue;
        std::printf("WWV's code: %+.3f after %.0f s\n", *h.ahead_s, h.s);
        CHECK(std::abs(*h.ahead_s - 3725.5) < 0.012);
        CHECK_EQ(h.name, "WWV");
    }
    // A clock that was never set can't go by marks alone.
    const TimeHeard h =
        hear(TimeGroup::wwv, carrier_in_noise(sent_time("BPM", noon + 960, 200), 20), noon + 960, 0, false);
    CHECK(!h.ahead_s.has_value());
}

// The clock is set while it listens, or the sound card's own clock is off: 80 ppm.
void drifting() {
    const double begins = noon + 21 * 60;
    const Samples s = sent_time("RWM", begins, 200);
    TimeEar ear(TimeGroup::rwm, true);
    size_t n = 0;
    in_pieces(s, 0, [&](double, auto piece) {
        ear.hear(begins + static_cast<double>(n) / rate * (1 + 80e-6), piece);
        n += piece.size();
    });
    const TimeHeard& h = ear.heard();
    // At its end the clock is 16 ms ahead, and what is asked is how far it is out now.
    if (CHECK(h.ahead_s.has_value())) CHECK(std::abs(*h.ahead_s) < 0.015);
}

void nobody() {
    auto all = nasty(130);
    all.emplace_back("noise", noise(360, 0.2f));
    all.emplace_back("speech", babble(180));
    all.emplace_back("a carrier", tone(180, 1000));
    for (const auto& [what, s] : all)
        for (const TimeGroup group : {TimeGroup::rwm, TimeGroup::wwv}) {
            const TimeHeard h = hear(group, s, noon + 11 * 60, 0);
            if (!CHECK(!h.ahead_s.has_value()))
                std::printf("%s was taken for %s\n", what.c_str(), h.name.c_str());
        }
    CHECK(hear(TimeGroup::rwm, noise(6, 0.2f), noon, 0).clear_db.value_or(99) < 5);
    // Holes, numbers that are none and jumps in a real one: it may find it or not, but no wrong time.
    Samples s = carrier_in_noise(sent_time("WWV", noon + 60, 300), 15);
    std::mt19937 random(4);
    for (int i = 0; i < 60; ++i) {
        const size_t at = random() % (s.size() - 6000);
        for (size_t k = 0; k < random() % 6000; ++k) s[at + k] = i % 3 == 0 ? NAN : i % 3 == 1 ? 12.0f : 0.0f;
    }
    const TimeHeard h = hear(TimeGroup::wwv, s, noon + 60, 0);
    if (h.ahead_s) CHECK(std::abs(*h.ahead_s) < 0.03);
}

void quiet_minutes() {
    CHECK_EQ(marks_soon(TimeGroup::rwm, noon + 60), 0);
    CHECK_EQ(marks_soon(TimeGroup::rwm, noon + 7 * 60 + 5), 3);
    CHECK_EQ(marks_soon(TimeGroup::rwm, noon + 12 * 60), 5);
    CHECK_EQ(marks_soon(TimeGroup::rwm, noon + 28 * 60), 1);
    CHECK_EQ(marks_soon(TimeGroup::rwm, noon + 57 * 60), 2);
    CHECK_EQ(marks_soon(TimeGroup::wwv, noon + 60), 5);
}

// ---- The code itself

void frames() {
    std::tm t{};
    t.tm_year = 128, t.tm_mday = 366, t.tm_hour = 23, t.tm_min = 59;
    const std::time_t end = timegm(&t);
    const std::string good = code_of(end);
    CHECK(read_code(good) == end);
    CHECK(read_code(code_of(1'798'718'400)) == std::time_t{1'798'718'400});
    CHECK(!read_code(std::string()).has_value());
    CHECK(!read_code(std::string(60, '0')).has_value());
    for (const size_t s : {0u, 9u, 59u, 12u, 30u}) {
        std::string bad = good;
        bad[s] = '?';
        CHECK(!read_code(bad).has_value());
    }
    std::string bad = good;
    bad[16] = bad[17] = bad[15] = '1';  // minute 79
    CHECK(!read_code(bad).has_value());
    bad = code_of(end - 366 * 86400);  // day 365 of a year that has no more
    bad[31] = '1';
    CHECK(!read_code(bad).has_value());
    bad = good;
    bad[52] = '1', bad[53] = '1', bad[54] = '1';  // another twenty years
    CHECK(!read_code(bad).has_value());
}

// Random minutes until 2045, half of them around the end of an hour, a day or a year. Such an end once gave
// wrong dates.
void dates() {
    std::mt19937 random(1);
    std::normal_distribution<float> any(0, 1);
    for (const float loud : {0.05f, 0.15f, 0.25f, 0.35f}) {
        int right = 0, wrong = 0, none = 0;
        for (int k = 0; k < 120; ++k) {
            std::time_t begins =
                1'767'225'600 + 60 * static_cast<std::time_t>(random() % (20 * 525'960 - 40));
            const std::time_t to_end = 60 * static_cast<std::time_t>(1 + random() % 10);
            if (k % 6 == 0) begins = begins / 3600 * 3600 + 3600 - to_end;
            if (k % 6 == 1) begins = begins / 86400 * 86400 + 86400 - to_end;
            if (k % 6 == 2) {
                std::tm t{};
                t.tm_year = 127 + static_cast<int>(random() % 19);
                t.tm_mday = 1;
                begins = timegm(&t) - to_end;
            }
            WwvDate date;
            for (int m = 0; m < 9; ++m) {
                std::string code = code_of(begins + 60 * m);
                code[52] = "01"[random() % 2], code[53] = "01"[random() % 2];  // the voice
                MinuteLevels levels;
                for (size_t s = 0; s < 60; ++s) {
                    const int lasts = code[s] == '-' ? 0 : code[s] == '0' ? 1 : code[s] == '1' ? 2 : 3;
                    for (int p = 0; p < 4; ++p)
                        levels[s][static_cast<size_t>(p)] =
                            std::abs((p < lasts ? 1 : 0.15f) + loud * any(random));
                }
                date.add(m, levels);
            }
            const auto got = date.look();
            ++(!got ? none : *got == begins ? right : wrong);
        }
        std::printf("Noise %.2f: %d right, %d wrong, %d without an answer\n", static_cast<double>(loud),
                    right, wrong, none);
        CHECK_EQ(wrong, 0);
        // With more noise it doesn't say, as one wrong date is worse than none.
        if (loud < 0.2f) CHECK(right > 110);
    }
    // Seconds in disorder are no date.
    WwvDate nonsense;
    for (int m = 0; m < 9; ++m) {
        MinuteLevels levels;
        for (auto& second : levels)
            for (float& part : second) part = std::abs(any(random));
        nonsense.add(m, levels);
        CHECK(!nonsense.look().has_value());
    }
}
}  // namespace

int main() {
    quiet_minutes();
    frames();
    dates();
    minutes();
    codes();
    drifting();
    nobody();
    return checks_failed();
}
