#pragma once
// Finds where a time station's minute begins, far below what a listener needs. First the second: all short
// pulses laid on one another. Then the minute: which of the sixty seconds goes on sounding after its pulse.
#include <complex>
#include <span>
#include <vector>

namespace ox::digital {
struct Pulses {
    double hz;             // of the keyed carrier or the tone, in the sound
    double long_s;         // the minute's
    double short_s;        // the second's
    bool between = false;  // shorter ones come in between, every tenth of a second
};

class MinuteMark {
public:
    struct Answer {
        bool found = false;  // it stands out. For setting a clock, wait until a later answer says the same
        double at = 0;       // the beginning of a minute, in seconds from the first sample
    };

    explicit MinuteMark(const Pulses& pulses);
    void hear(std::span<const float> samples);
    Answer look() const;  // every 5 s or so. It needs 62 s and two long pulses

private:
    static constexpr int kept = 500;  // steps a second

    int length() const { return static_cast<int>(steps_.size()); }
    std::vector<float> noise() const;
    static void only_above_the_others(std::vector<double>& second);
    int steps(double s) const { return static_cast<int>(s * kept + 0.5); }

    Pulses pulses_;
    std::complex<double> turn_{1, 0}, step_, sum_;
    int in_sum_ = 0;
    std::vector<std::complex<float>> steps_;
};
}  // namespace ox::digital
