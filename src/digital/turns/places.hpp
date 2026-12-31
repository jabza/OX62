#pragma once
// Where FT8, FT4, FT2, JS8 and WSPR are used: the same everywhere in the world.
#include <string>
#include <vector>

#include "digital/modes.hpp"

namespace ox::digital {
std::vector<Place> places_of(const std::string& mode);
}
