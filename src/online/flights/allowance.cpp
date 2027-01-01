// SPDX-License-Identifier: GPL-3.0-only
// The numbers are from OpenX6X00, under the LGPL 2.1 or later: see read.hpp.
#include "allowance.hpp"

#include <algorithm>

#include "../hostile.hpp"

namespace ox::online::flights {
namespace {
constexpr double minute = 60, hour = 3600, day = 86400;

int64_t day_of(double utc) {
    return static_cast<int64_t>(utc / day);
}
}  // namespace

int Allowance::today(double now) const {
    return day_of(now) == day_ ? count_ : 0;
}

void Allowance::asked(double now) {
    count_ = today(now) + 1;
    day_ = day_of(now);
    busy_until_ = 0;
}

void Allowance::too_much(double now, double wait_s) {
    busy_until_ = now + (wait_s > 0 ? std::clamp(wait_s, minute, day) : 15 * minute);
}

double Allowance::apart(double now, double open_s) const {
    return open_s > 3 * hour || today(now) >= many ? 3 * minute : minute;
}

double Allowance::free_at(double now) const {
    const double tomorrow = static_cast<double>(day_of(now) + 1) * day;
    return std::max(busy_until_, used_up(now) ? tomorrow : 0);
}

void Allowance::bring_back(const json& kept, double now) {
    day_ = static_cast<int64_t>(std::clamp(number_of(kept, "day").value_or(0), 0.0, 1e6));
    count_ = static_cast<int>(std::clamp(number_of(kept, "count").value_or(0), 0.0, double{most}));
    busy_until_ = std::min(number_of(kept, "busy_until").value_or(0), now + day);
}
}  // namespace ox::online::flights
