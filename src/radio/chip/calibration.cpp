// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW
//   src/hw/x6200/hw_x6200.c, the flow and the start: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
//   src/hw/x6200/hw_x6200.c: Copyright (c) 2026 RF.Guru

#include "calibration.hpp"

#include <algorithm>

namespace ox::chip {
namespace {
constexpr size_t open_at = 280, bias_at = 281, bands_at = 285, band_bytes = 20, switch_in_band = 16;

template <class T>
T number(const Block& b, size_t at) {
    T v = 0;
    for (size_t i = sizeof(T); i-- > 0;) v = static_cast<T>(v << 8 | b[at + i]);
    return v;
}

bool is_switch(size_t i) {
    return i >= bands_at && i < bands_at + block_bands * band_bytes &&
           (i - bands_at) % band_bytes >= switch_in_band;
}
bool is_bias(size_t i) {
    return i >= bias_at && i < bias_at + 4;
}
}  // namespace

bool looks_right(const Block& b) {
    if (b[open_at] > 1) return false;
    uint64_t below = 1'000'000;
    for (size_t i = 0; i < block_bands; ++i) {
        const size_t at = bands_at + i * band_bytes;
        const auto low = number<uint64_t>(b, at), high = number<uint64_t>(b, at + 8);
        if (low < below || high <= low || high > 60'000'000) return false;
        if (number<uint32_t>(b, at + switch_in_band) > 1) return false;
        below = high;
    }
    return true;
}

BandTable table_of(const Block& b) {
    BandTable t;
    t.open = b[open_at] != 0;
    for (size_t i = 0; i < block_bands; ++i)
        t.on[i] = number<uint32_t>(b, bands_at + i * band_bytes + switch_in_band);
    return t;
}

std::vector<Range> ranges_of(const Block& b) {
    std::vector<Range> r;
    for (size_t i = 0; i < block_bands; ++i) {
        const size_t at = bands_at + i * band_bytes;
        r.push_back({static_cast<int64_t>(number<uint64_t>(b, at)),
                     static_cast<int64_t>(number<uint64_t>(b, at + 8))});
    }
    return r;
}

bool same(const Block& a, const Block& b) {
    return std::equal(a.begin() + 1, a.end(), b.begin() + 1);
}

Block with_table(Block b, const BandTable& table) {
    b[open_at] = table.open;
    for (size_t i = 0; i < block_bands; ++i)
        for (size_t byte = 0; byte < 4; ++byte)
            b[bands_at + i * band_bytes + switch_in_band + byte] =
                static_cast<uint8_t>(table.on[i] >> (8 * byte));
    return b;
}

bool same_factory(const Block& a, const Block& b) {
    for (size_t i = 1; i < a.size(); ++i)
        if (a[i] != b[i] && i != open_at && !is_bias(i) && !is_switch(i)) return false;
    return true;
}

bool kept(const Block& written, const Block& back) {
    for (size_t i = 1; i < back.size(); ++i)
        if (written[i] != back[i] && !is_bias(i)) return false;
    return true;
}

Bias bias_of(const Block& b) {
    return {number<uint16_t>(b, bias_at), number<uint16_t>(b, bias_at + 2)};
}
}  // namespace ox::chip
