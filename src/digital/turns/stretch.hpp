#pragma once
// FT2 is FT4 at twice the speed. So FT4's decoder reads it when the sound is given at half the speed, and
// FT4's sound is FT2 when it's played at twice the speed.
#include <array>
#include <span>
#include <vector>

namespace ox::digital {
// Twice as many samples of the same sound, up to 3,000 Hz of it.
class Stretch {
public:
    std::vector<float> twice(std::span<const float> samples);

private:
    std::array<float, 16> last_{};
};

// Every second sample. Only for sound that has nothing above 3,000 Hz.
std::vector<float> half(std::span<const float> samples);
}  // namespace ox::digital
