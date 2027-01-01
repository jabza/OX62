#pragma once
// Pictures of a made-up spectrum: noise of a given strength, carriers in it, the receiver's own spike in the
// middle and the slopes of its filter at both ends.
#include <cmath>
#include <functional>
#include <random>
#include <vector>

#include "common/ring.hpp"

namespace air {
struct Carrier {
    double hz, dbm;
};

struct Air {
    std::function<double(double hz)> noise = [](double) { return -125.; };  // in each point, in dBm
    std::vector<Carrier> carriers;
    double spike_dbm = -70;
    unsigned seed = 62;
};

inline double watts(double dbm) {
    return std::pow(10, dbm / 10);
}

// 512 points, as Radio has them: the dial is on the one just above the middle. Each is the mean of three
// looks of the chip.
class Maker {
public:
    explicit Maker(Air air, double span_hz = 384'000)
        : air_(std::move(air)), span_(span_hz), dice_(air_.seed) {}

    ox::Line look(double dial) {
        constexpr int n = 512;
        ox::Line l;
        const double step = span_ / n;
        l.centre_hz = dial - step / 2;
        l.span_hz = span_ - step;
        std::gamma_distribution<double> three(3, 1. / 3);
        for (int i = 0; i < n; ++i) {
            const double hz = dial - span_ / 2 + i * step;
            double w = watts(air_.noise(hz)) * three(dice_);
            for (const Carrier& c : air_.carriers) {
                const double off = (hz - c.hz) / step;  // a window's own shape: two points wide
                if (std::abs(off) < 2) w += watts(c.dbm) * std::pow(std::cos(off * M_PI / 4), 4);
            }
            if (std::abs(i - n / 2) <= 1) w += watts(air_.spike_dbm);
            const double edge = std::max(0, 16 - std::min(i, n - 1 - i));
            l.db.push_back(static_cast<float>(10 * std::log10(w) - edge));
        }
        return l;
    }

private:
    Air air_;
    double span_;
    std::mt19937 dice_;
};
}  // namespace air
