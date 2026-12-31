#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

#include "olivia_code.hpp"

namespace ox::digital::text {
// How much one letter's row stands out of the 63 others, where the bits of a block were heard. About 3 in
// noise.
class OliviaFit {
public:
    explicit OliviaFit(int tones) : tones_(static_cast<size_t>(tones)), bits_(olivia::bits(tones)) {}
    // From the tones' powers, each against its usual one, to one number for each bit: -1 to 1. A carrier or
    // another signal under one of the tones counts little then.
    void bits(const float* powers, const float* usual, float* out) const;
    // bits(i): where the bits of the block's tone i are.
    template <class Bits>
    float operator()(Bits&& bits) const;
    size_t letters() const { return static_cast<size_t>(bits_); }

private:
    size_t tones_;
    int bits_;
};

template <class Bits>
float OliviaFit::operator()(Bits&& bits) const {
    float sum = 0;
    for (size_t letter = 0; letter < letters(); ++letter) {
        olivia::Row row;
        for (size_t i = 0; i < olivia::block; ++i) {
            const float bit = bits(i)[olivia::bit_at(letter, i, bits_)];
            row[i] = olivia::flipped(letter, i) ? -bit : bit;
        }
        olivia::which_row(row);
        float top = 0, all = 1e-20f;
        for (const float x : row) {
            all += x * x;
            top = std::max(top, x * x);
        }
        sum += std::sqrt(top / (all - top + 1e-20f) * (olivia::block - 1));
    }
    return sum / static_cast<float>(letters());
}
}  // namespace ox::digital::text
