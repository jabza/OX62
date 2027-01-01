// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/swr_guard.c: names no author. randal007 wrote it, says OpenX6X00's CREDITS.md

#include "guard.hpp"

#include <algorithm>
#include <utility>

namespace ox::radio {
using namespace std::chrono_literals;

namespace {
constexpr double bad = 2.0, very_bad = 3.0, least_watts = 0.5;
constexpr auto too_long = 2s;
constexpr auto cools_for = 30s;
}  // namespace

// As OpenX6X00's swr_guard.c does it, but for the end.
bool AntennaGuard::reading(Time now, bool sending, double watts, double swr, double set_watts) {
    if (!sending) {
        if (!last_ || now - *last_ < 1s) return false;
        began_.reset();
        last_.reset();
        hopeless_ = false;
        return std::exchange(most_, std::nullopt).has_value();
    }
    if (!began_) {
        began_ = now;
        bad_ = very_bad_ = 0ms;
    }
    const auto since = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_.value_or(now));
    last_ = now;
    // The first readings of a transmission jump, and without power there is nothing to measure.
    if (now - *began_ < 500ms || watts <= 0) return false;
    if (swr < very_bad) very_bad_ = 0ms;
    if (swr <= bad) {
        bad_ = 0ms;
        return false;
    }
    if (most_ == least_watts && swr >= very_bad && !hopeless_) {
        very_bad_ += std::min(since, 50ms);
        if (very_bad_ >= too_long) return hopeless_ = true;
    }
    bad_ += std::min(since, 50ms);
    if (bad_ < 300ms) return false;
    bad_ = 0ms;
    const double lower = std::max(least_watts, most_.value_or(set_watts) / 2);
    if (most_ == lower) return false;
    most_ = lower;
    return true;
}

bool HeatGuard::reading(Time now, bool too_hot) {
    const bool was = hot();
    if (too_hot)
        last_ = now;
    else if (last_ && now - *last_ >= cools_for)
        last_.reset();
    return hot() != was;
}
}  // namespace ox::radio
