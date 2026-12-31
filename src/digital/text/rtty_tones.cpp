#include "rtty_tones.hpp"

#include <algorithm>
#include <cmath>

namespace ox::digital::text {
RttyTones::RttyTones(const RttyKind& kind, float middle_hz, Heard heard)
    : heard_(std::move(heard)),
      every_(rate / 1500),
      slow_rate_(static_cast<double>(rate) / every_),
      baud_(kind.baud),
      shift_(kind.shift_hz),
      middle_(middle_hz),
      down_(rate / 20),
      filter_(low_pass(rate / 20, std::fabs(shift_) / 2 + 0.9 * baud_)),
      half_(static_cast<size_t>(std::lround(slow_rate_ / baud_ / 2))) {}

void RttyTones::feed(std::span<const float> sound) {
    for (const float sample : sound) {
        down_.add(sample, middle_ + off_);
        if (++until_next_ < every_) continue;
        until_next_ = 0;
        const Complex now = down_.through(filter_);
        look(now);
        sum(now);
    }
}

// Two tones the right distance apart, in the spectrum of the last few seconds.
void RttyTones::look(Complex now) {
    last_[looked_++ % looks] = now;
    if (looked_ < looks || looked_ % (looks / 2)) return;
    std::array<Complex, looks> x;
    for (size_t i = 0; i < looks; ++i) x[i] = last_[(looked_ + i) % looks] * bell(i, looks);
    fourier_(x);
    for (size_t i = 0; i < looks; ++i) band_[i] += (std::norm(x[i]) - band_[i]) * .12f;
    if (!looking_) return;

    const double bin = slow_rate_ / looks;
    float most = 0, all = 0;
    int places = 0;
    double best = 0;
    for (double hz = -reach_hz - off_; hz <= reach_hz - off_; hz += bin) {
        const float a = strength(hz + shift_ / 2), b = strength(hz - shift_ / 2);
        const float weak = std::min(a, b), strong = std::max(a, b);
        const float both = std::sqrt(weak * std::min(strong, 16 * weak));
        all += both;
        ++places;
        if (both > most) {
            most = both;
            best = hz;
        }
    }
    // Twice at the same place, so that it isn't noise.
    if (most > 1.35f * all / static_cast<float>(places) && std::fabs(best + off_ - before_) < 6 &&
        std::fabs(best) > 8) {
        off_ += best;
        turn_ = 0;
        band_.fill(0);
    }
    before_ = best + off_;
}

float RttyTones::strength(double hz) const {
    const double bin = slow_rate_ / looks;
    const long middle = std::lround(hz / bin), wide = std::lround(.5 * baud_ / bin);
    float sum = 0;
    for (long i = middle - wide; i <= middle + wide; ++i) sum += band_[static_cast<size_t>(i) % looks];
    return sum;
}

void RttyTones::sum(Complex now) {
    tone_ += shift_ / 2 / slow_rate_;
    tone_ -= std::floor(tone_);
    const Complex tone = turned(tone_);
    const size_t at = summed_ % sums, before = (at + sums - 1) % sums;
    mark_[at] = mark_[before] + now * std::conj(tone);
    space_[at] = space_[before] + now * tone;
    if (++summed_ % 100'000 == 0) {  // they would grow until small steps are lost in them
        const Complex mark = mark_[at], space = space_[at];
        for (Complex& c : mark_) c -= mark;
        for (Complex& c : space_) c -= space;
    }
    if (summed_ < 4 * half_) return;
    step_ += steps * baud_ / slow_rate_;
    if (step_ < 1) return;
    step_ -= 1;
    const auto part = [&](const std::array<Complex, sums>& tones, size_t halves_ago) {
        return tones[(at + sums - halves_ago * half_) % sums] -
               tones[(at + sums - (halves_ago + 1) * half_) % sums];
    };
    const Complex mark = part(mark_, 0), mark_before = part(mark_, 1);
    const Complex space = part(space_, 0), space_before = part(space_, 1);
    heard_({std::norm(mark_before + mark), std::norm(space_before + space), mark * std::conj(mark_before),
            space * std::conj(space_before)});
}

void RttyTones::follow(Complex turn, float weight) {
    turn_ = turn_ * .9f + turn;
    turn_weight_ = turn_weight_ * .9f + weight;
    if (std::abs(turn_) > .4f * turn_weight_)
        off_ = std::clamp(off_ + .1 * std::arg(turn_) / M_PI * baud_, -reach_hz, reach_hz);
}
}  // namespace ox::digital::text
