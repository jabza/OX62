// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/scan.c, src/scan.h: Copyright (c) 2026 RF.Guru

#pragma once
// Through a list of frequencies: a short look at each, a stop on one where somebody is on air, and on again
// when that has been quiet for a while. Scanner, CB channels and Watch decide with it what "on air" is.
//
// "On air" is a level: a fixed one, or Auto, 10 dB over what the frequency reads when it's quiet. Auto learns
// that as it goes. It knows no radio and no clock, so the tests run it as fast as the computer can: now is a
// number of milliseconds, and whoever uses it tunes to what next() says and hands in the readings.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ox::scanner {
using Ms = int64_t;

// What each of a list of frequencies reads when nobody is on air, in dBm.
class Quiet {
public:
    // Only those in one group are compared with each other: the same band, heard in the same way.
    void start(std::vector<std::string> groups);
    // Empty while nobody can know it.
    std::optional<double> at(size_t i) const;
    void learn(size_t i, double dbm);

private:
    std::vector<std::string> groups_;
    std::vector<std::optional<double>> dbm_;
};

class Engine {
public:
    enum class State { stopped, looking, on_air };

    static constexpr double over_quiet_db = 10;

    // A new list: nothing learned, nobody ignored, stopped.
    void start_list(std::vector<std::string> groups);
    void stop_at(std::optional<double> dbm) { fixed_ = dbm; }  // empty: Auto
    void wait(Ms ms) { wait_ = ms; }
    void ignore(size_t i, bool on);

    void start(size_t from, Ms now);  // round and round, until stop()
    // Each of these once, in this order, and then it's done().
    void look_at(std::vector<size_t> these, Ms now);
    void carry_on(Ms now);  // after stop(), from the next one
    void stop() { state_ = State::stopped; }
    void skip(Ms now);  // on to the next

    // A reading of the meter on the frequency that next() said last.
    void reading(Ms now, double dbm);
    // Every few milliseconds and after each reading: which to tune to now, or nothing when it stays.
    std::optional<size_t> next(Ms now);

    State state() const { return state_; }
    bool done() const { return once_ && state_ == State::stopped; }
    size_t size() const { return ignored_.size(); }
    size_t at() const { return at_; }
    int round() const { return round_; }  // from 1
    std::optional<Ms> round_took() const { return round_took_; }
    bool all_ignored() const;
    std::optional<double> level(size_t i) const;  // what stops it there. Empty while it learns
    Ms heard_nothing_since() const { return last_reading_; }

private:
    std::optional<size_t> first_from(size_t place) const;
    void go_on(Ms now);
    void tune(size_t place, Ms now);
    void judge(Ms now);

    Quiet quiet_;
    std::vector<bool> ignored_;
    std::vector<size_t> order_;
    std::optional<double> fixed_;
    Ms wait_ = 5000;
    State state_ = State::stopped;
    bool once_ = false, tune_now_ = false, whole_round_ = true;
    size_t place_ = 0, at_ = 0;  // in order_, and in the list
    int round_ = 1;
    Ms round_began_ = 0, tuned_ = 0, last_reading_ = 0, stopped_at_ = 0, last_on_air_ = 0;
    std::optional<Ms> round_took_;
    double sum_ = 0;
    int readings_ = 0;
};
}  // namespace ox::scanner
