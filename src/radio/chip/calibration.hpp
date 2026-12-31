#pragma once
// The chip's calibration block: 507 bytes of this radio's own factory measurements, and in the middle of them
// the table of bands the chip may transmit on. That table is the only thing that stops the hand microphone's
// talk button and the Morse key, because the chip obeys those without asking Linux.
//
// Only pure functions here. The link reads and writes the block, and only ever in the chip's memory: a cold
// start brings the factory's back.
//
// What we know of it comes from gdyuldin's x6200control and OpenX6X00's hw_x6200.c (both LGPL 2.1 or later).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/bands.hpp"

namespace ox::chip {
using Block = std::array<uint8_t, 507>;
constexpr size_t block_bands = 11;
using BandSwitches = std::array<uint32_t, block_bands>;  // 1 where the chip may transmit

struct BandTable {
    bool open = false;  // true: anywhere at all, whatever the switches say
    BandSwitches on{};
    bool operator==(const BandTable&) const = default;
};

// Whether the part we may change looks as we know it. If not, a later firmware moved things, and nothing in
// it may be written.
bool looks_right(const Block& b);
BandTable table_of(const Block& b);
std::vector<Range> ranges_of(const Block& b);

// Two readings are the same. Byte 0 changes by itself.
bool same(const Block& a, const Block& b);

// The same block with another table, and not one other byte changed.
Block with_table(Block b, const BandTable& table);
// The same factory measurements, whatever the table, the bias and the byte that changes by itself.
bool same_factory(const Block& a, const Block& b);
// Whether the chip kept what was written.
bool kept(const Block& written, const Block& back);

struct Bias {
    uint16_t driver, final;
};
Bias bias_of(const Block& b);
}  // namespace ox::chip
