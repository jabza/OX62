#pragma once
// What a hill's or a park's reference stands for, told by its shape.
#include <string>

namespace ox {
// "hill", "park", "island", "nature", "bunker", "lake", "history", "tower", "castle", "mill" or "lighthouse",
// and nothing for a shape nobody uses. The reference is in capitals.
std::string kind_of_place(const std::string& reference);
}  // namespace ox
