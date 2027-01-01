#pragma once
#include <cstdint>

namespace ox {
// The time of day, in microseconds since 1970, UTC. Not from C++'s own clock for it: on a 32-bit processor
// that one asks Linux in an old way and goes wrong in January 2038.
int64_t utc_us();
}  // namespace ox
