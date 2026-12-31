#pragma once
// Reads one block of Olivia: 64 tones, 3 to 5 letters.
#include <array>

#include "olivia_code.hpp"

namespace ox::digital::text {
struct OliviaBlock {
    int tones = 8;
    std::array<std::array<float, 32>, olivia::block> power{};  // [when][tone]
    std::array<float, 32> noise{};                             // of each tone
};
struct OliviaLetter {
    char text;
    float sure;  // 0 to 1
};
// The first bits(tones) of them are in use.
std::array<OliviaLetter, olivia::most_letters> read_block(const OliviaBlock& block);
}  // namespace ox::digital::text
