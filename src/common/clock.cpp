#include "clock.hpp"

#include <ctime>

namespace ox {
int64_t utc_us() {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    return int64_t(now.tv_sec) * 1'000'000 + now.tv_nsec / 1000;
}
}  // namespace ox
