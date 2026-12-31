#pragma once
#include <cstdint>
#include <ctime>

namespace ox {
// The one clock everything on the screen moves by: notices, blinking, holding a button. In tests it stands
// still until pass() is called, so a picture is always the same.
uint32_t now_ms();
void stand_still();
bool standing_still();
void pass(uint32_t ms);

// The time of day, in UTC. In tests it starts at 00:14:41 on 31 December 2026.
std::time_t utc_now();
}  // namespace ox
