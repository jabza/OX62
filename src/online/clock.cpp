#include "clock.hpp"

#include <algorithm>
#include <cmath>

#include "common/clock.hpp"

namespace ox::online {
namespace {
constexpr double first_year = 1767225600;  // 2026-01-01: before this, nobody has set the clock
constexpr double longest_s = 7 * 86400;
}  // namespace

double Clock::now() const {
    return now_ ? now_() : static_cast<double>(utc_us()) / 1e6;
}

bool Clock::is_set() const {
    return now() >= first_year;
}

Millis Clock::lasting(double seconds) const {
    return Millis(std::lround(std::ceil(std::clamp(seconds, 0.0, longest_s) * 1000 / speed_)));
}
}  // namespace ox::online
