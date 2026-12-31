#include "psk_symbols.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace ox::digital::text {
namespace {
constexpr double reach = 16 / 31.25;  // baud
}

PskSymbols::PskSymbols(float baud, float middle_hz, Heard heard)
    : heard_(std::move(heard)),
      baud_(baud),
      middle_(middle_hz),
      symbol_(static_cast<size_t>(std::lround(rate / baud))),
      part_(symbol_ / parts),
      down_(2 * symbol_) {
    // A symbol fades in and out over its neighbours, so the filter that fits it is two of them long.
    const auto fitting = [](size_t size) {
        std::vector<float> filter(size);
        for (size_t i = 0; i < size; ++i) filter[i] = bell(2 * i + 1, 2 * size);
        const float sum = std::accumulate(filter.begin(), filter.end(), 0.f);
        for (float& f : filter) f /= sum;
        return filter;
    };
    filter_ = fitting(2 * symbol_);
    short_filter_ = fitting(symbol_);
}

void PskSymbols::feed(std::span<const float> sound) {
    for (const float sample : sound) {
        down_.add(sample, middle_ + off_);
        if (++until_next_ < part_) continue;
        until_next_ = 0;
        look(down_.through(short_filter_));
        time(down_.through(filter_));
    }
}

// Squared, the 0s and 1s are gone and a line is left at twice the signal's distance. Half of the baud rate
// beside it a signal seems to read well, but every bit is wrong. That's why it's looked for even then.
void PskSymbols::look(Complex now) {
    // Back to where it was put, as off_ changes while this goes on.
    back_ += off_ * static_cast<double>(part_) / rate;
    back_ -= std::floor(back_);
    now *= turned(back_);
    squares_[looked_++ % looks] = now * now;
    if (looked_ < looks / 2 || looked_ % (looks / 4)) return;

    std::array<Complex, 2 * looks> x{};  // half of it empty, for finer steps
    for (size_t i = 0; i < looks; ++i) x[i] = squares_[(looked_ + i) % looks] * bell(i, looks);
    fourier_(x);
    const double step = baud_ * parts / static_cast<double>(x.size());
    const auto most = static_cast<int>(2 * reach * baud_ / step);
    float top = 0, sum = 0;
    int at = 0;
    for (int i = -most; i <= most; ++i) {
        const float power = std::norm(x[static_cast<size_t>(i) % x.size()]);
        sum += power;
        if (power > top) {
            top = power;
            at = i;
        }
    }
    const double off = at * step / 2;
    const float usual = sum / static_cast<float>(2 * most + 1);
    // Twice at the same place, so that it isn't noise.
    if (top > (makes_sense_ ? 24 : 12) * usual && std::fabs(off - before_) < 1 &&
        std::fabs(off - off_) > (makes_sense_ ? 6 : 1.5)) {
        off_ = off;
        turn_ = 0;
    }
    before_ = off;
}

// The part of a symbol in which the signal is strongest is its middle.
double PskSymbols::begins() const {
    std::complex<double> sum = 0;
    for (size_t i = 0; i < parts; ++i)
        sum += std::polar(loud_[i], -2 * M_PI * static_cast<double>(i) / parts);
    return -std::arg(sum) / (2 * M_PI) * parts;
}

void PskSymbols::time(Complex now) {
    last_ = {last_[1], last_[2], now};
    double& loud = loud_[static_cast<size_t>(part_now_ % parts)];
    loud += (std::norm(now) - loud) / 40;
    if (static_cast<double>(part_now_) >= next_ + 1) {
        // The middle lies between two parts.
        const auto after = static_cast<float>(next_ - static_cast<double>(part_now_ - 2));
        const Complex symbol = after > 1 ? last_[1] : last_[0] * (1 - after) + last_[1] * after;
        double late = begins() - std::fmod(next_, parts);
        late -= parts * std::round(late / parts);
        next_ += parts + std::clamp(late * (symbols_ < 24 ? .4 : .12), -1., 1.);
        follow(symbol);
        ++symbols_;
        heard_(symbol);
    }
    ++part_now_;
}

// How far the phase turns from symbol to symbol, doubled, so that it doesn't matter which bits were sent.
void PskSymbols::follow(Complex symbol) {
    const Complex turn = symbol * std::conj(std::exchange(symbol_before_, symbol));
    const float strong = std::abs(turn) + 1e-20f;
    turn_ = turn_ * .97 + std::complex<double>(turn * turn / strong);
    turn_weight_ = turn_weight_ * .97 + strong;
    const double steady = std::abs(turn_) / turn_weight_;
    if (steady > .25)
        off_ =
            std::clamp(off_ + .02 * steady * std::arg(turn_) / (4 * M_PI) * baud_, -.7 * baud_, .7 * baud_);
}
}  // namespace ox::digital::text
