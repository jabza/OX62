#pragma once
// The letters of a callsign, as dots.
#include <cstdint>

namespace ox::digital {
constexpr int letter_w = 16, letter_h = 32;
extern const char* const letters_there;  // which ones, in the order of letters
extern const uint16_t letters[][letter_h];  // the leftmost dot is the highest bit
}  // namespace ox::digital
