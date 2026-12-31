#pragma once
// The first half of reading RTTY: how strong each of the two tones was over the last bit, eight times a bit.
// It also finds the pair of tones when it begins up to 60 Hz beside it, and follows it.
#include <array>
#include <functional>
#include <span>
#include <vector>

#include "down.hpp"
#include "teletype.hpp"

namespace ox::digital::text {
class RttyTones {
public:
    static constexpr int steps = 8;  // a bit
    struct Bit {
        float mark, space;  // the power of each
        Complex mark_turn,
            space_turn;  // from the bit's first half to its second, which tells how far off it is
    };
    using Heard = std::function<void(const Bit&)>;

    RttyTones(const RttyKind& kind, float middle_hz, Heard heard);
    void feed(std::span<const float> sound);
    // Whether to look for the pair elsewhere, because nothing can be read here.
    void look_around(bool on) { looking_ = on; }
    // How the tones turned over the last letter, half a bit at a time.
    void follow(Complex turn, float sure);
    float hz() const { return static_cast<float>(middle_ + off_); }

private:
    void look(Complex now);
    void sum(Complex now);
    float strength(double hz) const;

    static constexpr double reach_hz = 60;
    static constexpr size_t looks = 512;  // samples in one look at the band
    static constexpr size_t sums = 256;

    Heard heard_;
    int every_;
    double slow_rate_, baud_, shift_, middle_, off_ = 0;
    Down down_;
    std::vector<float> filter_;
    int until_next_ = 0;

    Fourier fourier_{looks};
    std::array<Complex, looks> last_{};
    std::array<float, looks> band_{};
    size_t looked_ = 0;
    double before_ = 1e9;
    bool looking_ = true;

    // Sums since the beginning, so that the sum over any time is one from another.
    std::array<Complex, sums> mark_{}, space_{};
    size_t half_, summed_ = 0;  // half a bit in samples
    double tone_ = 0, step_ = 0;
    Complex turn_ = 0;
    float turn_weight_ = 0;
};
}  // namespace ox::digital::text
