#include "olivia_signals.hpp"

#include <algorithm>
#include <cmath>

namespace ox::digital::text {
namespace {
constexpr float band_middle_hz = (Signals::low_hz + Signals::high_hz) / 2;
constexpr float needed = 3.7f;
constexpr float newest = .3f;                                          // of the average over the blocks
constexpr auto between = static_cast<size_t>(OliviaTones::steps / 2);  // two places
}  // namespace

OliviaSignals::OliviaSignals(const OliviaKind& kind)
    : fit_(kind.tones),
      width_hz_(static_cast<float>(kind.width_hz)),
      wide_(static_cast<size_t>((high_hz - low_hz) / OliviaTones::step_hz)),
      places_((wide_ - static_cast<size_t>(OliviaTones::steps * kind.tones)) / between),
      usual_(wide_),
      bits_(block * places_ * fit_.letters()),
      fits_(block * places_),
      tones_(band_middle_hz, static_cast<int>(wide_), true, [this](std::span<const float> p) { hear(p); }) {}

void OliviaSignals::hear(std::span<const float> powers) {
    const float part = std::max(1.f / static_cast<float>(now_ + 1), 1.f / block);
    for (size_t i = 0; i < wide_; ++i) usual_[i] += (powers[i] - usual_[i]) * part + 1e-20f;
    const auto phase = static_cast<size_t>(now_ % block);
    for (size_t place = 0; place < places_; ++place) {
        const size_t at = place * between;
        fit_.bits(&powers[at], &usual_[at], &bits_[(phase * places_ + place) * fit_.letters()]);
        if (now_ < block) continue;
        const float now = fit_([&](size_t i) {
            const size_t step = (phase + block - steps * (olivia::block - 1 - i)) % block;
            return &bits_[(step * places_ + place) * fit_.letters()];
        });
        float& fits = fits_[phase * places_ + place];
        fits += (now - fits) * std::max(newest, 1.f / static_cast<float>(now_ / block));
    }
    ++now_;
}

std::vector<float> OliviaSignals::now() const {
    std::vector<float> best(places_), found;
    if (now_ < 3 * block) return found;
    for (size_t phase = 0; phase < block; ++phase)
        for (size_t place = 0; place < places_; ++place)
            best[place] = std::max(best[place], fits_[phase * places_ + place]);
    const auto step_hz = static_cast<float>(OliviaTones::step_hz) * between;
    const auto apart = static_cast<size_t>(.6f * width_hz_ / step_hz);
    for (size_t i = 0; i < places_; ++i) {
        if (best[i] < needed) continue;
        const auto from = best.begin() + static_cast<long>(i - std::min(i, apart));
        const auto to = best.begin() + static_cast<long>(std::min(places_, i + apart + 1));
        if (std::max_element(from, to) == best.begin() + static_cast<long>(i))
            found.push_back(low_hz + width_hz_ / 2 + static_cast<float>(i) * step_hz);
    }
    return found;
}
}  // namespace ox::digital::text
