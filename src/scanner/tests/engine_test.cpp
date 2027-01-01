// The engine with a pretend meter and a pretend clock. From OpenX6X00's tools/propagation/prop_test.c, whose
// numbers for a run of ten frequencies these are.
#include "scanner/engine.hpp"

#include <cmath>
#include <functional>
#include <random>

#include "check.hpp"
#include "scanner/lists.hpp"

using namespace ox::scanner;

namespace {
// A radio that answers 100 ms after it was tuned, and then ten times a second.
struct Run {
    explicit Run(size_t n, std::function<double(size_t, Ms)> strength)
        : engine(), strength(std::move(strength)) {
        engine.start_list(std::vector<std::string>(n, "20m voice"));
    }
    void go(Ms ms, const std::function<void()>& each = {}) {
        for (const Ms end = now + ms; now < end; now += 10) {
            if (const auto to = engine.next(now)) {
                tuned = *to;
                visits.push_back(*to);
                answers = now + 100;
            }
            if (answering && now >= answers) {
                engine.reading(now, strength(tuned, now));
                answers = now + 100;
            }
            const bool on = engine.state() == Engine::State::on_air;
            if (on && !was_on) stops.push_back({engine.at(), now, 0});
            if (!on && was_on) stops.back().to = now;
            was_on = on;
            if (each) each();
        }
    }

    struct Stop {
        size_t at;
        Ms from, to;
    };
    Engine engine;
    std::function<double(size_t, Ms)> strength;
    Ms now = 0, answers = 0;
    size_t tuned = 0;
    bool answering = true, was_on = false;
    std::vector<size_t> visits;
    std::vector<Stop> stops;
};

double hiss() {
    static std::mt19937 dice(62);
    static std::normal_distribution<double> d(0, 1);
    return d(dice);
}

// Ten that are quiet at -115 dBm. Somebody talks on the fifth from 4 s on, for 3 s.
double a_call(size_t i, Ms now) {
    return (i == 4 && now >= 4000 && now < 7000 ? -90 : -115) + hiss();
}

void finds_a_call() {
    for (const std::optional<double> level : {std::optional<double>(), std::optional(-100.)}) {
        Run r(10, a_call);
        r.engine.stop_at(level);
        r.engine.wait(2000);
        r.engine.start(0, 0);
        Ms longest = 0;
        r.go(14'000, [&] { longest = std::max(longest, r.engine.round_took().value_or(0)); });
        CHECK_EQ(r.stops.size(), 1u);
        CHECK_EQ(r.stops[0].at, 4u);
        CHECK(r.stops[0].from >= 4000 && r.stops[0].from < 6200);
        // Two seconds after the last of it, and not a second more.
        CHECK(r.stops[0].to >= 8900 && r.stops[0].to <= 9300);
        CHECK(r.engine.round() >= 4);
        CHECK(r.engine.round_took().has_value());
        CHECK(*r.engine.round_took() >= 1200);      // 120 ms each
        CHECK(longest >= 1200 && longest <= 1500);  // the stop doesn't count
        if (!level) CHECK(std::abs(*r.engine.level(0) + 105) < 3);
    }
}

void the_first_look_only_learns() {
    // With nothing to compare it with, a station that was there from the start is taken for silence.
    Run r(3, [](size_t i, Ms) { return i == 0 ? -80. : -115.; });
    r.engine.start(0, 0);
    r.go(3000);
    CHECK(r.stops.empty());
    CHECK_EQ(*r.engine.level(0), -70);
    // With enough others, it isn't.
    Run many(10, [](size_t i, Ms) { return i == 0 ? -80. : -115.; });
    many.engine.start(0, 0);
    many.go(4000);
    CHECK(!many.stops.empty());
    CHECK_EQ(many.stops[0].at, 0u);
    CHECK_EQ(*many.engine.level(0), -105);
}

void other_bands_say_nothing() {
    // Four on a noisy band and five on a quiet one. The quiet ones would make the noisy ones stop.
    Engine e;
    e.start_list({"80m voice", "80m voice", "80m voice", "80m voice", "fm", "fm", "fm", "fm", "fm"});
    e.start(0, 0);
    Ms now = 0;
    for (size_t at = 0; now < 20'000; now += 10) {
        if (const auto to = e.next(now)) at = *to;
        if (now % 100 == 0) e.reading(now, at < 4 ? -80 : -120);
        CHECK(e.state() == Engine::State::looking);
    }
    CHECK_EQ(*e.level(0), -70);
    CHECK_EQ(*e.level(8), -110);
}

void noise_that_rises() {
    // Ten dB more in half a minute stops it nowhere, once it has had the time to follow.
    Run r(10, [](size_t, Ms now) { return -115 + std::min(20., static_cast<double>(now) / 6000); });
    r.engine.start(0, 0);
    r.go(180'000);
    CHECK(r.stops.empty());
}

void stays_through_a_pause() {
    // 2 dB under the level is still the same voice, 4 dB isn't.
    for (const auto& [dbm, stays] : {std::pair(-102., true), std::pair(-104., false)}) {
        Run r(3, [&](size_t i, Ms now) { return i != 1 ? -120. : now < 2000 ? -90. : dbm; });
        r.engine.stop_at(-100);
        r.engine.wait(1000);
        r.engine.start(0, 0);
        r.go(6000);
        CHECK_EQ(r.stops.size(), 1u);
        CHECK_EQ(r.engine.state() == Engine::State::on_air, stays);
    }
}

void skip_and_ignore() {
    Run r(3, [](size_t i, Ms) { return i == 1 ? -80. : -115.; });
    r.engine.stop_at(-100);
    r.engine.start(0, 0);
    r.go(1000);
    CHECK(r.engine.state() == Engine::State::on_air);
    CHECK_EQ(r.engine.at(), 1u);
    r.engine.skip(r.now);
    r.go(10);
    CHECK_EQ(r.tuned, 2u);
    r.engine.ignore(1, true);
    r.visits.clear();
    r.go(5000);
    CHECK_EQ(r.stops.size(), 1u);
    for (const size_t i : r.visits) CHECK(i != 1);

    for (const size_t i : {0u, 2u}) r.engine.ignore(i, true);
    CHECK(r.engine.all_ignored());
    r.go(1000);
    CHECK(r.engine.state() == Engine::State::stopped);
    r.engine.start(0, r.now);
    CHECK(r.engine.state() == Engine::State::stopped);
    CHECK(!r.engine.next(r.now));
}

void each_once() {
    Run r(10, [](size_t i, Ms) { return i == 7 ? -80. : -115.; });
    r.engine.stop_at(-100);
    r.engine.wait(500);
    r.engine.ignore(3, true);
    r.engine.look_at({8, 3, 7, 1}, 0);
    r.go(2000);  // it never goes on from 7 by itself
    CHECK(!r.engine.done());
    r.engine.skip(r.now);
    r.go(1000);
    CHECK(r.engine.done());
    CHECK((r.visits == std::vector<size_t>{8, 7, 1}));
    r.engine.look_at({}, r.now);
    CHECK(r.engine.done());
}

void a_radio_that_doesnt_answer() {
    Run r(10, [](size_t, Ms) { return -115.; });
    r.answering = false;
    r.engine.start(0, 0);
    r.go(3000);
    CHECK_EQ(r.visits.size(), 4u);  // 750 ms each, and then the next
    CHECK_EQ(r.engine.heard_nothing_since(), 0);
    CHECK(r.stops.empty());
    CHECK(!r.engine.level(0));
}

// 760 channels and the pretend radio's 250 ms a look: the sum has to be quick enough for the chip too.
void a_night_of_airband() {
    std::vector<std::string> groups;
    for (const Place& p : airband().places) groups.push_back(quiet_group(p, 1));
    CHECK_EQ(groups.size(), 760u);
    Engine e;
    e.start_list(groups);
    e.start(0, 0);
    int looks = 0;
    for (Ms now = 0; now < 3600 * 1000; now += 250) {
        e.reading(now, -115 + hiss());
        looks += e.next(now).has_value();
        CHECK(e.state() == Engine::State::looking);
    }
    CHECK(looks > 14'000);
}
}  // namespace

int main() {
    finds_a_call();
    the_first_look_only_learns();
    other_bands_say_nothing();
    noise_that_rises();
    stays_through_a_pause();
    skip_and_ignore();
    each_once();
    a_radio_that_doesnt_answer();
    a_night_of_airband();
    return checks_failed();
}
