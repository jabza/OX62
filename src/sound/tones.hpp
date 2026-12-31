#pragma once
// The sounds the radio makes itself.
#include <vector>

namespace ox {
std::vector<float> press_beep(int rate, double volume);  // volume 0 to 1
std::vector<float> start_up_sound(int rate, double volume);
}  // namespace ox
