#include "moment.hpp"

#include <ctime>

namespace ox {
static bool still = false;
static uint32_t passed = 1000;  // LVGL takes 0 for a clock nobody has started

uint32_t now_ms() {
    if (still) return passed;
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return uint32_t(now.tv_sec) * 1000 + uint32_t(now.tv_nsec / 1'000'000);
}
void stand_still() {
    still = true;
}
bool standing_still() {
    return still;
}
void pass(uint32_t ms) {
    passed += ms;
}
std::time_t utc_now() {
    constexpr std::time_t in_tests = 1798676080;
    return still ? in_tests + passed / 1000 : std::time(nullptr);
}
}  // namespace ox
