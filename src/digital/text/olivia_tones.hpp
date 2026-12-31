#pragma once
// The first half of reading Olivia: how strong every tone is, four times a tone's length and in steps of a
// quarter of their distance.
#include <array>
#include <functional>
#include <span>
#include <vector>

#include "down.hpp"

namespace ox::digital::text {
class OliviaTones {
public:
    static constexpr int steps = 4;                   // a tone, in time and in frequency
    static constexpr double step_hz = 31.25 / steps;  // the same number of steps a second as in frequency
    // The powers of so many steps, the middle one half a tone above the middle of the signal.
    using Heard = std::function<void(std::span<const float>)>;

    // The whole band is heard for finding signals. Half of the steps in time are enough for that.
    OliviaTones(float middle_hz, int wide, bool whole_band, Heard heard);
    void feed(std::span<const float> sound);

private:
    void look();

    Heard heard_;
    double middle_;
    int every_, until_next_ = 0;  // samples
    size_t looks_every_;
    std::vector<float> filter_, window_, powers_;
    Down down_;
    Fourier fourier_;
    std::vector<Complex> last_, x_;
    size_t heard_samples_ = 0;
};
}  // namespace ox::digital::text
