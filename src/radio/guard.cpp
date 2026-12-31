#include "guard.hpp"

#include <algorithm>
#include <utility>

namespace ox::radio {
using namespace std::chrono_literals;

// As OpenX6X00's swr_guard.c does it.
bool AntennaGuard::reading(Time now, bool sending, double watts, double swr, double set_watts) {
    if (!sending) {
        if (!last_ || now - *last_ < 1s) return false;
        began_.reset();
        last_.reset();
        return std::exchange(most_, std::nullopt).has_value();
    }
    if (!began_) {
        began_ = now;
        bad_ = 0ms;
    }
    const auto since = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_.value_or(now));
    last_ = now;
    // The first readings of a transmission jump, and without power there is nothing to measure.
    if (now - *began_ < 500ms || watts <= 0) return false;
    if (swr <= 2.0) {
        bad_ = 0ms;
        return false;
    }
    bad_ += std::min(since, 50ms);
    if (bad_ < 300ms) return false;
    bad_ = 0ms;
    const double lower = std::max(0.5, most_.value_or(set_watts) / 2);
    if (most_ == lower) return false;
    most_ = lower;
    return true;
}
}  // namespace ox::radio
