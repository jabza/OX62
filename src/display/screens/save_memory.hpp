#pragma once
#include "../display.hpp"

namespace ox {
// Saves what the radio is on now. GEN's Memory button and the apps use the same words for it.
void save_memory(Display& display);
// The same for another frequency.
void save_memory(Display& display, int64_t hz, const std::string& mode, const std::string& name);
}  // namespace ox
