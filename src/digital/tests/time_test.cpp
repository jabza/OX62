// The turns, the clock, and sound that is never out of step.
#include <cmath>
#include <random>
#include <utility>

#include "check.hpp"
#include "digital/ears.hpp"
#include "digital/modes.hpp"
#include "digital/turn_clock.hpp"
#include "until.hpp"

using namespace ox;
using namespace ox::digital;
using Steady = std::chrono::steady_clock;

namespace {
constexpr double midnight = 1798761600;  // 2027-01-01

void turns_begin_with_the_day() {
    for (double s : {15.0, 7.5, 3.75, 120.0, 10.0, 6.0, 30.0}) {
        CHECK_EQ(turn_at(midnight, s).begins, midnight);
        CHECK(turn_at(midnight, s).even());
        CHECK(!turn_at(midnight + s, s).even());
        CHECK_EQ(turn_at(midnight + s - 0.001, s).begins, midnight);
        CHECK_EQ(turn_at(midnight - 0.001, s).begins, midnight - s);
        CHECK(!turn_at(midnight - 0.001, s).even());
        const Turn third = turn_at(midnight, s).after(3);
        CHECK_EQ(third.begins, midnight + 3 * s);
        CHECK_EQ(third.ends(), midnight + 4 * s);
        CHECK(!third.even());
        // The last of the day, where a sum of small errors would show.
        const double last = midnight + 86400 - s;
        CHECK_EQ(turn_at(last + s / 2, s).begins, last);
        CHECK(!turn_at(last, s).even());
    }
}

void each_turn_is_told_once() {
    Loop loop;
    // Turns of half a second, and somebody sets the clock.
    const auto began = Steady::now();
    double start = midnight + 0.4;
    const Clock clock([&] { return start + std::chrono::duration<double>(Steady::now() - began).count(); });
    CHECK(clock.is_set());
    std::vector<double> told;
    double latest = 0;
    Turns turns(loop, clock, [&](const Turn& t) {
        told.push_back(t.begins);
        latest = std::max(latest, clock.now() - t.begins);
        CHECK(clock.now() >= t.begins);
    });
    CHECK(!turns.now());
    turns.follow(0.5);
    CHECK_EQ(turns.now()->begins, midnight);
    CHECK(wait_for(loop, 5000, [&] { return told.size() == 3; }));
    CHECK_EQ(told[0], midnight + 0.5);
    CHECK_EQ(told[2], midnight + 1.5);
    CHECK(latest < 0.1);

    start += 3600;
    told.clear();
    CHECK(wait_for(loop, 5000, [&] { return told.size() == 2; }));
    CHECK(told[0] >= midnight + 3601);
    CHECK(told[1] > told[0]);
    turns.follow(0);
    told.clear();
    wait_for(loop, 700);
    CHECK_EQ(told.size(), 0u);
    CHECK(!turns.now());
    CHECK(!Clock([] { return 1000.0; }).is_set());
}

void our_clock_is_out() {
    ClockOff off;
    for (int i = 0; i < 20; ++i) off.heard(midnight, 1000, 1.4f);
    CHECK(!off.s(midnight));  // one station, however often
    for (const auto& [hz, late] :
         {std::pair{1100.0f, 1.3f}, {1150.0f, 1.4f}, {1200.0f, 1.5f}, {1250.0f, 1.6f}})
        off.heard(midnight, hz, late);
    off.heard(midnight, 2000, -9);  // one whose own clock is wrong
    CHECK(off.s(midnight + 100).has_value());
    CHECK(std::abs(*off.s(midnight + 100) - 1.4) < 0.01);
    CHECK(!off.s(midnight + 301));
}

// ---- Joining the pieces

struct Joined {
    explicit Joined(const Clock& c) : joiner(c, [this](const Sound& s) { take(s); }) {}
    void take(const Sound& s) {
        if (s.anew)
            ++anew;
        else
            worst_step = std::max(worst_step, std::abs(s.time - next));
        next = s.time + static_cast<double>(s.samples.size()) / rate;
        // A click marks a whole second of the clock.
        for (size_t i = 0; i < s.samples.size(); ++i)
            if (s.samples[i] > 0.5f) clicks.push_back(s.time + static_cast<double>(i) / rate);
        samples += s.samples.size();
    }
    Joiner joiner;
    std::vector<double> clicks;
    size_t samples = 0;
    int anew = 0;
    double next = 0, worst_step = 0;
};

// 10 minutes from a sound card whose clock is 200 parts in a million fast, with every piece up to 4 ms early
// or late, and now and then some lost, or just one.
void in_step_for_long() {
    const auto zero = Steady::now();
    const Clock clock([&] { return midnight + std::chrono::duration<double>(Steady::now() - zero).count(); });
    Joined joined(clock);
    std::mt19937 random(1);
    std::uniform_real_distribution<double> waver(-0.004, 0.004);
    constexpr size_t n = 256;
    const double real_rate = rate * 1.0002;
    double at = 0;
    size_t lost = 0;
    std::vector<float> piece(n);
    const auto pieces = static_cast<size_t>(600 * real_rate / n);
    for (size_t i = 0; i < pieces; ++i, at += n / real_rate) {
        for (size_t k = 0; k < n; ++k) {
            const double t = at + static_cast<double>(k) / real_rate;
            piece[k] = std::floor(t) != std::floor(t - 1 / real_rate) ? 1.0f : 0.0f;
        }
        if ((i % 1000 > 990 || i % 1000 == 500) && ++lost) continue;
        joined.joiner.piece(piece, zero + std::chrono::duration_cast<Steady::duration>(
                                              std::chrono::duration<double>(at + waver(random))));
    }
    CHECK(lost > 200);
    CHECK_EQ(joined.anew, 1);
    CHECK(joined.clicks.size() > 550);
    double worst = 0;
    for (double t : joined.clicks) worst = std::max(worst, std::abs(t - std::round(t)));
    CHECK(worst < 0.01);
    CHECK(joined.worst_step < 0.002);
    // Nothing is missing, and there is no more than the card gave.
    CHECK(std::abs(static_cast<double>(joined.samples) - 600 * real_rate) < 0.05 * rate);
}

// PipeWire gives a piece every 21 ms, and leaves one out when a program isn't ready. What comes after it
// stands where it was heard.
void one_piece_lost() {
    const auto zero = Steady::now();
    const Clock clock([&] { return midnight + std::chrono::duration<double>(Steady::now() - zero).count(); });
    Joined joined(clock);
    std::vector<float> piece(256);
    for (size_t i = 0; i < 100; ++i) {
        piece[0] = i == 20 || i == 60 ? 1.0f : 0.0f;
        if (i == 19 || i == 40 || i == 42) continue;
        joined.joiner.piece(piece, zero + std::chrono::nanoseconds(i * 256 * 1'000'000'000 / rate));
    }
    CHECK_EQ(joined.samples, 100u * 256);
    CHECK_EQ(joined.anew, 1);
    CHECK_EQ(joined.clicks.size(), 2u);
    CHECK(std::abs(joined.clicks[0] - midnight - 20 * 256.0 / rate) < 0.0005);
    CHECK(std::abs(joined.clicks[1] - midnight - 60 * 256.0 / rate) < 0.0005);
}

void holes_and_overlaps() {
    const auto zero = Steady::now();
    double set = midnight;
    const Clock clock([&] { return set + std::chrono::duration<double>(Steady::now() - zero).count(); });
    Joined joined(clock);
    const std::vector<float> sound(1200, 0.1f);
    const auto at = [&](double s) {
        return zero + std::chrono::duration_cast<Steady::duration>(std::chrono::duration<double>(s));
    };
    joined.joiner.piece(sound, at(0));
    joined.joiner.piece(sound, at(5));  // 4.9 s are missing
    CHECK_EQ(joined.samples, size_t{5 * rate + 1200});
    joined.joiner.piece(sound, at(5.05));  // half of it was there already
    CHECK_EQ(joined.samples, size_t{5 * rate + 1800});
    joined.joiner.piece(sound, at(4));  // all of it
    CHECK_EQ(joined.samples, size_t{5 * rate + 1800});
    CHECK_EQ(joined.anew, 1);
    CHECK(std::abs(joined.next - midnight - 5.15) < 0.001);
    CHECK(joined.worst_step < 0.001);

    set += 100;  // somebody sets the clock
    joined.joiner.piece(sound, at(5.15));
    CHECK_EQ(joined.anew, 2);
    CHECK(std::abs(joined.next - midnight - 105.25) < 0.001);
    joined.joiner.piece(sound, at(4000));  // too long to fill
    CHECK_EQ(joined.anew, 3);
    CHECK(joined.samples < size_t{6 * rate});
    joined.joiner.piece({}, at(4000.1));
    CHECK_EQ(joined.anew, 3);
}

void where_a_mode_opens() {
    const std::vector<Place> places{{"40m", 7'074'000}, {"20m", 14'074'000}, {"15m", 21'074'000}};
    CHECK_EQ(nearest_place(places, "15m", "40m"), 2u);
    CHECK_EQ(nearest_place(places, "", "40m"), 0u);
    CHECK_EQ(nearest_place(places, "17m", ""), 1u);
    CHECK_EQ(nearest_place({{"40m", 1}}, "17m", ""), 0u);
    CHECK_EQ(nearest_place({}, "17m", ""), 0u);
    Mode m;
    CHECK(m.kind("") && !m.kind("fast"));
}
}  // namespace

int main() {
    turns_begin_with_the_day();
    each_turn_is_told_once();
    our_clock_is_out();
    in_step_for_long();
    one_piece_lost();
    holes_and_overlaps();
    where_a_mode_opens();
    return checks_failed();
}
