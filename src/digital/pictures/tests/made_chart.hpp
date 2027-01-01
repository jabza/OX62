#pragma once
// A weather chart as a station sends it, made by ourselves: a frame, curves and something like letters.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "digital/pictures/chart_finish.hpp"
#include "made_sound.hpp"

namespace ox::digital {
// 0 black, 255 white
inline uint8_t chart_dot(int x, int y) {
    if (x < 12 || x > chart_width - 14 || y < 4 || x % 400 == 200) return 0;
    for (int k = 0; k < 6; ++k)
        if (std::abs(y - (60 * k + 90 * std::sin((x + 130 * k) / 210.0))) < 2) return 0;
    const int cell = x / 60 * 7 + y / 45 * 13;  // signs of 40 x 30 dots, with gaps
    if (cell % 5 == 0 && x % 60 < 40 && y % 45 < 30 && (x % 60 / 8 * 3 + y % 45 / 6 * 5 + cell) % 3 == 0)
        return 0;
    return 255;
}

struct MadeChart {
    int lines = 300;
    double ppm = 0;     // how fast the station's clock is against ours
    double off_hz = 0;  // how far the radio is off
    bool start = true, pulses = true, stop = true;
    bool words = false;  // lines of small, fat letters in it, as on a station's own notices
};

// Some of their strokes are as far apart as the stripes of a stop tone.
inline uint8_t words_dot(int x, int y) {
    if (y % 50 >= 25 || x < 100 || x >= 1300 || x % 150 >= 120) return 255;
    switch (x / 24 * 7 % 5) {
        case 0:
        case 1:
        case 2:
            return x % 8 < 4 ? 0 : 255;  // m
        case 3:
            return x % 24 < 5 || x % 24 >= 15 ? 0 : 255;  // o
        default:
            return x % 24 < 5 ? 0 : 255;  // l
    }
}

inline double chart_shade(const MadeChart& c, double t) {  // 0 to 1, or -1 when it's over
    const auto square = [&](double hz) { return static_cast<int64_t>(t * hz * 2) % 2 ? 0.0 : 1.0; };
    if (c.start) {
        if (t < 5) return square(300);
        t -= 5;
    }
    double line = t / 0.5;
    if (c.pulses) {
        if (line < 40) return line - std::floor(line) >= 0.95 ? 1 : 0;
        line -= 40;
    }
    if (line < c.lines) {
        const int y = static_cast<int>(line);
        const int x = std::min(chart_width - 1, static_cast<int>((line - y) * chart_width));
        return (c.words ? words_dot(x, y) : chart_dot(x, y)) / 255.0;
    }
    t = (line - c.lines) * 0.5;
    if (!c.stop) return -1;
    if (t < 5) return square(450);
    return t < 12 ? 0 : -1;
}

inline Samples sent_chart(const MadeChart& c) {
    Samples out;
    double phase = 0;
    for (size_t i = 0;; ++i) {
        const double shade = chart_shade(c, static_cast<double>(i) / rate * (1 + c.ppm * 1e-6));
        if (shade < 0) return out;
        phase = std::fmod(phase + 2 * M_PI * (1500 + c.off_hz + 800 * (shade - 0.5)) / rate, 2 * M_PI);
        out.push_back(static_cast<float>(0.3 * std::sin(phase)));
    }
}

// 1: the same chart. It may be a few dots to one side and begin a few lines later.
inline double like_the_chart(const Raster& got, int first_line = 0) {
    double best = -1;
    for (int down = first_line - 3; down <= first_line + 3; ++down)
        for (int side = -24; side <= 24; side += 2) {
            double n = 0, a = 0, b = 0, aa = 0, bb = 0, ab = 0;
            for (int y = 10; y + 10 < got.h; y += 3)
                for (int x = 30; x + 30 < got.w; x += 5) {
                    const double p = *got.at(x, y), q = chart_dot(x + side, y + down);
                    ++n, a += p, b += q, aa += p * p, bb += q * q, ab += p * q;
                }
            if (n == 0) continue;
            best =
                std::max(best, (ab / n - a / n * b / n) /
                                   (std::sqrt((aa / n - a / n * a / n) * (bb / n - b / n * b / n)) + 1e-9));
        }
    return best;
}
}  // namespace ox::digital
