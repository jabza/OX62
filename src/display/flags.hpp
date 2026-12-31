#pragma once
#include <string_view>

#include "draw.hpp"

namespace ox {
// The flag of a country, 16 x 12, by its two letters: "gb". Nothing for one that isn't known.
void draw_flag(Canvas& canvas, int x, int y, std::string_view country);
}  // namespace ox
