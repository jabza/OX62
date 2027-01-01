#pragma once
// For the tests of SSTV: a picture sent by our own sender, and everything that is read of it.
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "digital/pictures/sstv/sstv_next.hpp"
#include "digital/pictures/sstv_finder.hpp"
#include "made_sound.hpp"

namespace ox::digital {
inline const sstv_mode* mode_of(const std::string& name) {
    for (int i = 0; i < sstv_mode_count(); ++i)
        if (name == sstv_mode_at(i)->name) return sstv_mode_at(i);
    return nullptr;
}

// Smooth colours with two shapes that have edges.
inline Raster landscape(int w, int h) {
    Raster out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* dot = out.at(x, y);
            dot[0] = static_cast<uint8_t>(40 + 170 * x / w);
            dot[1] = static_cast<uint8_t>(200 - 150 * y / h);
            dot[2] = static_cast<uint8_t>(90 + 60 * (x + y) / (w + h));
            const bool house = x > w / 4 && x < w / 2 && y > h / 3 && y < 3 * h / 4;
            if (house) dot[0] = 210, dot[1] = 60, dot[2] = 50;
        }
    return out;
}

inline Samples sent(const std::string& kind, double clock_ppm = 0) {
    const sstv_mode* m = mode_of(kind);
    Raster r = landscape(m->width, m->height);
    const image in{r.w, r.h, r.dots.data()};
    long n = 0;
    float* s = sstv_encode(m, &in, rate, clock_ppm, &n);
    Samples out(s, s + n);
    std::free(s);
    for (float& x : out) x *= 0.3f;
    return out;
}

// Moves all frequencies, as a radio does that is tuned beside it.
inline Samples shifted(const Samples& s, double hz) {
    // Good enough here: the picture before the shift is one frequency at a time, so a Hilbert filter of 101
    // taps gives its other half.
    constexpr int half = 50;
    Samples out(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        double q = 0;
        for (int k = -half; k <= half; ++k) {
            if (k % 2 == 0) continue;
            const auto at = static_cast<int64_t>(i) - k;
            if (at < 0 || at >= std::ssize(s)) continue;
            q += s[static_cast<size_t>(at)] * 2 / (M_PI * k) * (0.54 + 0.46 * std::cos(M_PI * k / half));
        }
        const double a = 2 * M_PI * hz * static_cast<double>(i) / rate;
        out[i] = static_cast<float>(s[i] * std::cos(a) - q * std::sin(a));
    }
    return out;
}

// How alike two pictures are, in dB. rows: only the first so many.
inline double alike(const Raster& got, int rows) {
    const Raster want = landscape(got.w, got.h);
    double sum = 0;
    const size_t n = static_cast<size_t>(rows) * got.w * 3;
    for (size_t i = 0; i < n; ++i) sum += std::pow(got.dots[i] - want.dots[i], 2);
    return 10 * std::log10(255 * 255 / (sum / static_cast<double>(n) + 1e-9));
}

struct Listening {
    std::vector<Drawn> all;
    int nothing = 0;
    SstvFinder finder{[this](Drawn d) { all.push_back(std::move(d)); }, [this] { ++nothing; },
                      [] { return false; }};
    double time = 1000;

    void hear(const Samples& s) {
        in_pieces(s, time, [this](double t, std::span<const float> piece) { finder.hear(t, piece); });
        time += static_cast<double>(s.size()) / rate;
    }
    std::vector<Drawn> ended() const {
        std::vector<Drawn> out;
        for (const Drawn& d : all)
            if (d.ended && !d.none) out.push_back(d);
        return out;
    }
};
}  // namespace ox::digital
