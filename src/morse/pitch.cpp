#include "pitch.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ox::morse {
namespace {
constexpr int look_every = 4;    // rows of 40 ms
constexpr int reach = 6;         // tones of 12.5 Hz to each side
constexpr float over_noise = 3;  // of the strongest one
constexpr float again_hz = Tones::step_hz;
constexpr float furthest_hz = 300;
constexpr int finder_needs = 3 * rate;  // after a turn of the dial
}  // namespace

void Pitch::forget() {
    tones_.forget();
    about_ = hz_ = before_ = 0;
    rows_ = samples_moving_ = 0;
}

void Pitch::moved(float hz) {
    const float to = about_ + hz;
    if (!about_ || std::fabs(hz) > furthest_hz || to < Tones::hz(0) || to > Tones::hz(Tones::count - 1))
        return forget();
    about_ = to;
    if (hz_ > 0) hz_ += hz;
    if (before_ > 0) before_ += hz;
    tones_.forget();
    rows_ = 0;
    samples_moving_ = finder_needs;
}

bool Pitch::hear(std::span<const float> sound, const Keyed& keyed) {
    if (keyed.hz > 0) {
        about_ = keyed.hz;
        noise_ = keyed.noise;
        samples_moving_ = 0;
    } else if (samples_moving_ > 0) {
        samples_moving_ -= static_cast<int>(sound.size());
    } else if (about_ > 0) {
        const bool had = hz_ > 0;
        forget();
        return had;
    }
    if (!about_) return false;
    bool looked = false;
    while (!sound.empty()) {
        bool row = false;
        sound = sound.subspan(tones_.hear(sound, row));
        if (!row || ++rows_ < look_every) continue;
        rows_ = 0;
        // Noise has a tone now and then, but not the same one twice in a row.
        const float now = look();
        hz_ = now > 0 && std::fabs(now - before_) < again_hz ? now : 0;
        before_ = now;
        looked = true;
    }
    return looked;
}

float Pitch::look() const {
    const int middle = static_cast<int>(std::lround(about_ / Tones::step_hz)) - Tones::first;
    const int from = std::max(0, middle - reach), to = std::min(Tones::count - 1, middle + reach);
    std::array<float, Tones::count> power{};
    for (int t = from; t <= to; ++t)
        for (int r = tones_.rows() - look_every; r < tones_.rows(); ++r)
            power[static_cast<size_t>(t)] += tones_.at(r, t) / look_every;
    const auto best =
        static_cast<int>(std::max_element(power.begin() + from, power.begin() + to + 1) - power.begin());
    // The noise comes up in their pauses when the receiver's gain does, and then at every tone here.
    auto sorted = power;
    const auto middle_one = sorted.begin() + (from + to) / 2;
    std::nth_element(sorted.begin() + from, middle_one, sorted.begin() + to + 1);
    if (power[static_cast<size_t>(best)] < over_noise * std::max(noise_, *middle_one)) return 0;
    float sum = 0, weight = 0;
    for (int t = std::max(from, best - 1); t <= std::min(to, best + 1); ++t) {
        const float w = power[static_cast<size_t>(t)];
        sum += w * static_cast<float>(t);
        weight += w;
    }
    return Tones::hz(sum / weight);
}
}  // namespace ox::morse
