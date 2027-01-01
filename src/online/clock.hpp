#pragma once
// The time. All parts ask this one, so a test can set it, and let it run faster.
#include <functional>

#include "common/loop.hpp"

namespace ox::online {
class Clock {
public:
    // speed: how many of its seconds go by in one of ours.
    explicit Clock(std::function<double()> now = {}, double speed = 1)
        : now_(std::move(now)), speed_(speed) {}

    double now() const;   // UTC, in seconds
    bool is_set() const;  // false when nobody ever told the radio the time

    Millis lasting(double seconds) const;  // how long the loop has to wait for that many of its seconds
    Millis until(double utc) const { return lasting(utc - now()); }

private:
    std::function<double()> now_;
    double speed_;
};
}  // namespace ox::online
