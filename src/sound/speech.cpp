// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/voice_messages.c: Copyright (c) 2026 Giovanni Ricciardi IU1WXY

#include "speech.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ox {
namespace {
// The filter and its numbers are from OpenX6X00's src/voice_messages.c: the hand microphone's input carries
// hum (multiples of 33 to 40 Hz) and a whistle at 781 Hz, measured with nobody talking. 250 to 3000 Hz is all
// that single sideband sends.
class Filter {
public:
    enum Kind { above, below, without };
    Filter(Kind kind, double hz, double q, int rate) {
        const double w = 2 * M_PI * hz / rate, c = std::cos(w), a = std::sin(w) / (2 * q), a0 = 1 + a;
        const double edge = kind == above ? (1 + c) / 2 : (1 - c) / 2;
        b0_ = b2_ = (kind == without ? 1 : edge) / a0;
        b1_ = (kind == without ? -2 * c : kind == above ? -2 * edge : 2 * edge) / a0;
        a1_ = -2 * c / a0;
        a2_ = (1 - a) / a0;
    }
    void run(std::span<float> samples) {
        for (float& s : samples) {
            const double x = s, y = b0_ * x + z1_;
            z1_ = b1_ * x - a1_ * y + z2_;
            z2_ = b2_ * x - a2_ * y;
            s = static_cast<float>(y);
        }
    }

private:
    double b0_, b1_, b2_, a1_, a2_, z1_ = 0, z2_ = 0;
};

float peak(std::span<const float> samples) {
    float p = 0;
    for (const float s : samples) p = std::max(p, std::fabs(s));
    return p;
}

// Quiet is less than this part of the loudest. A little is kept, because words begin and end softly.
constexpr float quiet = 0.05f;
constexpr double keep_s = 0.1;

std::vector<float> without_quiet_ends(const std::vector<float>& samples, int rate) {
    const float limit = peak(samples) * quiet;
    const auto loud = [&](float s) { return std::fabs(s) > limit; };
    const auto first = std::find_if(samples.begin(), samples.end(), loud);
    const auto last = std::find_if(samples.rbegin(), samples.rend(), loud).base();
    if (first >= last) return {};
    const auto keep = static_cast<std::ptrdiff_t>(keep_s * rate);
    return {first - std::min(keep, first - samples.begin()), last + std::min(keep, samples.end() - last)};
}
}  // namespace

std::vector<float> clean_speech(std::vector<float> samples, int rate) {
    for (Filter f : {Filter(Filter::above, 250, 0.707, rate), Filter(Filter::above, 250, 0.707, rate),
                     Filter(Filter::below, 3000, 0.707, rate), Filter(Filter::below, 3000, 0.707, rate),
                     Filter(Filter::without, 781, 10, rate)})
        f.run(samples);
    if (level_db(samples) < heard_nothing_db) return {};
    samples = without_quiet_ends(samples, rate);
    const float gain = loudest / peak(samples);
    for (float& s : samples) s *= gain;
    return samples;
}

void change_level(std::span<float> samples, double db) {
    // Rounds off what would go over, instead of cutting it flat. Below half of the most, nothing is changed.
    constexpr float knee = loudest / 2;
    const auto gain = static_cast<float>(std::pow(10, db / 20));
    const bool over = peak(samples) * gain > loudest;
    for (float& s : samples) {
        s *= gain;
        const float size = std::fabs(s);
        if (over && size > knee)
            s = std::copysign(knee + (loudest - knee) * std::tanh((size - knee) / (loudest - knee)), s);
    }
}

double level_db(std::span<const float> samples) {
    return std::max(-100.0, 20 * std::log10(static_cast<double>(peak(samples)) + 1e-9));
}
}  // namespace ox
