#pragma once
// The date and the time that WWV sends, one pulse a second at 100 Hz beside its carrier.
//
// It works on the carrier's own phase, so a dial that is some Hz off changes nothing. The station's other
// tones are multiples of 100 Hz too, and cancel over a cycle.
//
// From OpenX6X00's src/time_code.c (LGPL-2.1-or-later, Copyright 2026 Joeri Van Dooren ON6URE / Guru-RF), for
// 12,000 samples a second.
#include <array>
#include <complex>
#include <cstdint>
#include <ctime>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ox::digital {
constexpr int code_first_year = 2026;  // the first of the twenty years that can be told apart

// The strength of the 100 Hz in four parts of each second. It lasts through the first in every pulse, the
// second in a 1 and a marker, the third in a marker only, and never through the last.
using MinuteLevels = std::array<std::array<float, 4>, 60>;

// 60 pulses, '0', '1', 'P' for a marker and '-' for none, to the beginning of their minute. Nothing unless
// all of them are as they have to be.
std::optional<std::time_t> read_code(const std::string& pulses);
// The same from the levels of one minute.
std::optional<std::time_t> read_code(const MinuteLevels& levels);

class TimeCode {
public:
    explicit TimeCode(int carrier_hz);  // in the sound, a multiple of 25
    void hear(std::span<const float> samples);
    // The minute that begins at this sample, which may lie between two. The last 64 s are there.
    bool whole(double start) const;
    MinuteLevels levels(double start) const;

private:
    struct Cycle {
        std::complex<float> tone;  // of the 100 Hz
        float power = 0;           // of the carrier
    };
    void hear(float sample);

    std::vector<std::complex<float>> turn_;
    int64_t carrier_;
    int64_t samples_ = 0, cycle_ = 0;
    std::vector<std::complex<float>> box_;  // the last 10 ms, on the carrier
    std::complex<double> sum_;
    std::vector<Cycle> cycles_;
};
}  // namespace ox::digital
