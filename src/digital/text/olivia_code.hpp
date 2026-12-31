#pragma once
// The code of Olivia. A block of 64 tones holds one letter for each bit that a tone stands for: 3 of them
// with 8 tones, 4 with 16, 5 with 32. Each letter is spread over the whole block, so that it survives a fade
// or a carrier on one of the tones.
#include <array>
#include <span>
#include <string_view>

namespace ox::digital::text {
struct OliviaKind {
    std::string_view name;  // as in Mode's kinds
    int tones, width_hz;
};
// nullptr when there is none of that name.
const OliviaKind* olivia_kind(std::string_view name);

namespace olivia {
constexpr int block = 64;           // tones
constexpr float baud = 31.25f;      // tones a second, and how far apart they are
constexpr size_t most_letters = 5;  // in a block

constexpr int bits(int tones) {
    return tones == 8 ? 3 : tones == 16 ? 4 : 5;
}
// The bits that a tone stands for. Neighbours differ in one of them.
constexpr int bits_of(int tone) {
    tone ^= tone >> 4;
    tone ^= tone >> 2;
    return tone ^ tone >> 1;
}
constexpr int tone_of(int bits) {
    return bits ^ bits >> 1;
}
// A letter's bits move on to the next bit of the tone with every tone.
constexpr size_t bit_at(size_t letter, size_t tone, int bits) {
    return (letter + tone) % static_cast<size_t>(bits);
}
// Half of the bits are turned round, by a fixed pattern that no other signal has.
constexpr bool flipped(size_t letter, size_t tone) {
    return 0xE257E6D0291574ECull >> ((letter * 13 + tone) & 63) & 1;
}
using Row = std::array<float, block>;
// From 64 bits to how well each of the 64 rows of the code fits, and back.
void which_row(Row& bits);
void from_rows(Row& rows);
}  // namespace olivia
}  // namespace ox::digital::text
