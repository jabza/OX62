#include "turn_cutter.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ox::digital {
namespace {
// What goes out begins near the beginning of its turn, and error correction makes up for some that is
// missing.
constexpr double may_miss = 0.2;

size_t samples_in(double s) {
    return static_cast<size_t>(std::lround(s * rate));
}
}  // namespace

TurnCutter::TurnCutter(double turn_s, double wanted_s, To to)
    : turn_s_(turn_s),
      whole_(samples_in(turn_s)),
      wanted_(samples_in(wanted_s)),
      may_miss_(samples_in(turn_s * may_miss)),
      to_(std::move(to)) {}

void TurnCutter::hear(const Sound& piece) {
    if (piece.anew) turn_.reset();
    double time = piece.time;
    for (auto left = piece.samples; !left.empty();) {
        const Turn turn = turn_at(time + 0.5 / rate, turn_s_);
        const auto at = std::min(samples_in(std::max(time - turn.begins, 0.0)), whole_ - 1);
        const size_t n = std::min(left.size(), whole_ - at);
        take(turn, at, left.first(n));
        left = left.subspan(n);
        time += static_cast<double>(n) / rate;
    }
}

void TurnCutter::take(const Turn& turn, size_t at, std::span<const float> samples) {
    // The time of a piece wavers by a sample or two, so the turn before may seem to come back.
    if (turn_ && turn.begins < turn_->begins) return;
    if (!turn_ || turn_->begins != turn.begins) {
        turn_.reset();
        if (at > may_miss_) return;
        turn_ = turn;
        have_ = 0;
        to_.begins(turn);
        silence(at);
    }
    give(samples);
}

void TurnCutter::silence(size_t samples) {
    static const std::vector<float> nothing(1200);
    for (; samples; samples -= std::min(samples, nothing.size()))
        give(std::span(nothing).first(std::min(samples, nothing.size())));
}

void TurnCutter::give(std::span<const float> samples) {
    const auto some = samples.first(std::min(samples.size(), wanted_ - have_));
    if (some.empty()) return;
    have_ += some.size();
    to_.sound(some);
    if (have_ == wanted_) to_.ends();
}
}  // namespace ox::digital
