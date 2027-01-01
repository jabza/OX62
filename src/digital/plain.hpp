#pragma once
// A copy of a piece of sound for a thread of its own. What isn't a number, or is far too loud to be sound,
// becomes silence: one such sample would stay in a filter for ever.
#include <cmath>
#include <span>
#include <vector>

namespace ox::digital {
inline std::vector<float> plain(std::span<const float> samples) {
    std::vector<float> out(samples.begin(), samples.end());
    for (float& x : out)
        if (!(std::abs(x) < 16)) x = 0;
    return out;
}
}  // namespace ox::digital
