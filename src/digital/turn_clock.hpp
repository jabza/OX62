#pragma once
// The time, and the turns that follow from it. Everybody in FT8, FT4, FT2, JS8 and WSPR sends in turns that
// begin at the same moment all over the world, so all of it goes by UTC.
#include <chrono>
#include <functional>
#include <map>
#include <optional>

#include "common/loop.hpp"

namespace ox::digital {
// The radio's clock, or one that a test holds.
class Clock {
public:
    using Moment = std::chrono::steady_clock::time_point;  // on the clock that nobody sets
    explicit Clock(std::function<double()> now = {}) : now_(std::move(now)) {}
    double now() const;  // UTC, in seconds
    double at(Moment then) const;
    Moment moment(double utc) const;
    bool is_set() const;  // false when nobody ever told the radio the time

private:
    double apart() const;  // UTC less the other clock
    std::function<double()> now_;
};

struct Turn {
    double begins = 0;  // UTC
    double s = 0;       // how long it is
    double ends() const { return begins + s; }
    // Two stations in contact take turns, so one has the even ones and the other the odd ones. The first of
    // each day is even.
    bool even() const;
    Turn after(int turns) const { return {begins + turns * s, s}; }
};

// The turn that this moment is in. turn_s is 15 for FT8, 7.5 for FT4, 3.75 for FT2, 120 for WSPR, and 15,
// 10, 6 or 30 for JS8: whole numbers of them fit into a day.
Turn turn_at(double time, double turn_s);

// Calls began at the beginning of each turn, also after the clock was set.
class Turns {
public:
    Turns(Loop& loop, const Clock& clock, std::function<void(const Turn&)> began);
    ~Turns() { loop_.cancel(timer_); }
    Turns(const Turns&) = delete;
    Turns& operator=(const Turns&) = delete;

    void follow(double turn_s);  // 0: no turns any more
    std::optional<Turn> now() const;

private:
    void wait();
    Loop& loop_;
    const Clock& clock_;
    std::function<void(const Turn&)> began_;
    double turn_s_ = 0, last_ = 0;
    Loop::Id timer_ = 0;
};

// How far our clock is out, going by the stations we hear. They are all on time, so when most of them come
// late it's our clock that is fast.
class ClockOff {
public:
    void heard(double time, float mark_hz, float late_s);
    // + is fast. Nothing with fewer than five stations in the last five minutes.
    std::optional<double> s(double now) const;
    void forget() { late_.clear(); }

private:
    struct Late {
        double time;
        float s;
    };
    std::map<int, Late> late_;  // the newest at each place in the sound, as a station keeps to its own
};
}  // namespace ox::digital
