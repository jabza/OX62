#include "olivia_tones.hpp"

#include <cmath>

namespace ox::digital::text {
namespace {
// The shape in which Olivia's tones fade in and out over their neighbours: each is four times as long as one.
float shape(size_t i, size_t size) {
    const double a = 2 * M_PI * static_cast<double>(i) / static_cast<double>(size);
    return static_cast<float>(1 - 2.1373197349 * std::cos(a) + 1.1207588117 * std::cos(2 * a) +
                              .0165609232 * std::cos(3 * a));
}
}  // namespace

OliviaTones::OliviaTones(float middle_hz, int wide, bool whole_band, Heard heard)
    : heard_(std::move(heard)),
      middle_(middle_hz),
      every_(whole_band ? 3 : 6),
      looks_every_(whole_band ? 64 : 16),
      filter_(low_pass(static_cast<size_t>(12 * every_), whole_band ? 1900 : 950)),
      powers_(static_cast<size_t>(wide)),
      down_(filter_.size()),
      fourier_(whole_band ? 512 : 256),
      last_(whole_band ? 512 : 256),
      x_(last_.size()) {
    for (size_t i = 0; i < last_.size(); ++i) window_.push_back(shape(i, last_.size()));
}

void OliviaTones::feed(std::span<const float> sound) {
    for (const float sample : sound) {
        down_.add(sample, middle_);
        if (++until_next_ < every_) continue;
        until_next_ = 0;
        last_[heard_samples_++ % last_.size()] = down_.through(filter_);
        if (heard_samples_ >= last_.size() && heard_samples_ % looks_every_ == 0) look();
    }
}

void OliviaTones::look() {
    const size_t size = last_.size();
    for (size_t i = 0; i < size; ++i) x_[i] = last_[(heard_samples_ + i) % size] * window_[i];
    fourier_(x_);
    for (size_t i = 0; i < powers_.size(); ++i)  // the lowest tone is half a tone above the lower edge
        powers_[i] = std::norm(x_[(i + size - powers_.size() / 2 + steps / 2) % size]);
    heard_(powers_);
}
}  // namespace ox::digital::text
