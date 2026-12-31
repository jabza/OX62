#include "stretch.hpp"

#include <algorithm>
#include <cmath>

namespace ox::digital {
namespace {
constexpr int taps = 16;

// What lies halfway between the two samples in the middle.
std::array<float, taps> between() {
    std::array<float, taps> h{};
    double sum = 0;
    for (int i = 0; i < taps; ++i) {
        const double x = i - (taps - 1) / 2.0;
        const double window = 0.5 + 0.5 * std::cos(2 * M_PI * x / (taps + 1));
        h[static_cast<size_t>(i)] = static_cast<float>(std::sin(M_PI * x) / (M_PI * x) * window);
        sum += h[static_cast<size_t>(i)];
    }
    for (float& v : h) v /= static_cast<float>(sum);
    return h;
}
}  // namespace

std::vector<float> Stretch::twice(std::span<const float> samples) {
    static const auto h = between();
    std::vector<float> all(last_.begin(), last_.end());
    all.insert(all.end(), samples.begin(), samples.end());
    std::vector<float> out;
    out.reserve(samples.size() * 2);
    for (size_t i = 1; i <= samples.size(); ++i) {
        float middle = 0;
        for (size_t k = 0; k < taps; ++k) middle += h[k] * all[i + k];
        out.push_back(all[i + taps / 2 - 1]);
        out.push_back(middle);
    }
    std::copy(all.end() - taps, all.end(), last_.begin());
    return out;
}

std::vector<float> half(std::span<const float> samples) {
    std::vector<float> out((samples.size() + 1) / 2);
    for (size_t i = 0; i < out.size(); ++i) out[i] = samples[2 * i];
    return out;
}
}  // namespace ox::digital
