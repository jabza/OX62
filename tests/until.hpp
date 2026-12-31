#pragma once
// For the tests: running the loop until something is true.
#include <chrono>

#include "common/loop.hpp"

namespace ox {
// Runs the loop until fn answers something other than 0 or false. False when that takes too long.
template <class Fn>
bool wait_for(Loop& loop, int limit_ms, Fn fn) {
    const auto end = std::chrono::steady_clock::now() + Millis(limit_ms);
    while (std::chrono::steady_clock::now() < end) {
        if (fn()) return true;
        sd_event_run(loop.raw(), 5000);
    }
    return static_cast<bool>(fn());
}
inline void wait_for(Loop& loop, int ms) {
    wait_for(loop, ms, [] { return false; });
}
}  // namespace ox
