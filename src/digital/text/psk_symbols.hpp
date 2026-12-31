#pragma once
// The first half of reading PSK31 and PSK63: one number for each symbol, with the signal's strength and phase
// in the middle of it. It finds where the symbols begin, and the signal itself when it's up to 16 Hz beside
// where it was put (32 Hz in PSK63), and follows it.
#include <array>
#include <functional>
#include <span>
#include <vector>

#include "down.hpp"

namespace ox::digital::text {
class PskSymbols {
public:
    using Heard = std::function<void(Complex)>;
    PskSymbols(float baud, float middle_hz, Heard heard);
    void feed(std::span<const float> sound);
    // Whether what is heard makes sense. Then the signal is only looked for elsewhere if it's clearly there.
    void makes_sense(bool yes) { makes_sense_ = yes; }
    float hz() const { return static_cast<float>(middle_ + off_); }

private:
    static constexpr int parts = 8;       // of a symbol
    static constexpr size_t looks = 512;  // parts in one look for the signal, two seconds of PSK31

    void look(Complex now);
    void time(Complex now);
    void follow(Complex symbol);
    double begins() const;

    Heard heard_;
    double baud_, middle_, off_ = 0;
    size_t symbol_, part_, until_next_ = 0;  // in samples
    Down down_;
    std::vector<float> filter_, short_filter_;

    Fourier fourier_{2 * looks};
    std::array<Complex, looks> squares_{};
    size_t looked_ = 0;
    double back_ = 0, before_ = 1e9;
    bool makes_sense_ = false;

    std::array<Complex, 3> last_{};  // of the signal, one part of a symbol apart
    std::array<double, parts> loud_{};
    int64_t part_now_ = 0, symbols_ = 0;
    double next_ = parts;

    Complex symbol_before_ = 0;
    std::complex<double> turn_ = 0;
    double turn_weight_ = 1e-9;
};
}  // namespace ox::digital::text
