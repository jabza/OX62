#include "quiet.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>

#include "digital/turn_clock.hpp"

namespace ox::digital {
namespace {
constexpr float beside_hz = 10;     // to the next signal
constexpr double nearly_all = 0.9;  // of a turn: some of its sound is still on the way when the next begins

// The usual short way to a spectrum, in place. It runs twelve times a second, so nothing better is needed.
void transform(std::vector<std::complex<float>>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n / 2;
        for (; j & bit; bit /= 2) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len *= 2)
        for (size_t k = 0; k < len / 2; ++k) {
            const double angle = -2 * M_PI * static_cast<double>(k) / static_cast<double>(len);
            const auto turn = std::polar(1.0f, static_cast<float>(angle));
            for (size_t i = k; i < n; i += len) {
                const auto other = x[i + len / 2] * turn;
                x[i + len / 2] = x[i] - other;
                x[i] += other;
            }
        }
}
}  // namespace

void Quiet::follow(double turn_s) {
    turn_s_ = turn_s;
    moved();
}

void Quiet::moved() {
    samples_.clear();
    now_ = before_ = {};
}

double Quiet::turn_blocks() const {
    return nearly_all * turn_s_ * rate / block;
}

void Quiet::hear(const Sound& piece) {
    if (piece.anew) moved();
    const double turn = turn_at(piece.time, turn_s_).begins;
    if (std::exchange(turn_, turn) != turn) before_ = std::exchange(now_, {});
    samples_.insert(samples_.end(), piece.samples.begin(), piece.samples.end());
    while (samples_.size() >= block) add();
}

void Quiet::add() {
    std::vector<std::complex<float>> x(block);
    for (size_t i = 0; i < block; ++i) {
        const double window = 0.5 - 0.5 * std::cos(2 * M_PI * static_cast<double>(i) / block);
        x[i] = samples_[i] * static_cast<float>(window);
    }
    samples_.erase(samples_.begin(), samples_.begin() + block);
    transform(x);
    for (size_t i = 0; i < now_.power.size(); ++i) now_.power[i] += std::norm(x[i]);
    ++now_.blocks;
}

std::optional<float> Quiet::place(float width_hz, float from_hz, float to_hz) const {
    if (now_.blocks + before_.blocks < turn_blocks()) return {};
    constexpr float bin_hz = static_cast<float>(rate) / block;
    const auto loud = [&](float hz) {
        double sum = 0;
        const auto last = static_cast<size_t>(std::lround((hz + width_hz + beside_hz) / bin_hz));
        for (auto i = static_cast<size_t>(std::lround((hz - beside_hz) / bin_hz)); i <= last; ++i)
            sum += now_.power[i] + before_.power[i];
        return sum;
    };
    float best = from_hz;
    double least = loud(from_hz);
    for (float hz = from_hz; hz <= to_hz; hz += bin_hz)
        if (const double l = loud(hz); l < least) best = hz, least = l;
    return std::round(best);
}
}  // namespace ox::digital
