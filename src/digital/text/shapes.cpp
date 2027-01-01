#include "shapes.hpp"

#include <algorithm>
#include <cmath>

#include "digital/reader.hpp"

namespace ox::digital::text {
namespace {
constexpr float bin_hz = static_cast<float>(rate) / 4096;
constexpr float needed = 1.7f;  // times the usual power
constexpr int first_looks = 6;  // about a second
constexpr int most_looks = 25;  // in the average, about four seconds
constexpr int low = static_cast<int>(Signals::low_hz / bin_hz),
              high = static_cast<int>(Signals::high_hz / bin_hz);
}  // namespace

Shapes::Shapes(bool psk, float width_hz, float baud)
    : psk_(psk), width_(std::fabs(width_hz)), baud_(baud), last_(size), powers_(size / 2) {}

void Shapes::feed(std::span<const float> sound) {
    for (const float s : sound) {
        last_[heard_++ % size] = s;
        if (heard_ >= size && heard_ % (size / 2) == 0) look();
    }
}

void Shapes::look() {
    std::vector<Complex> x(size);
    for (size_t i = 0; i < size; ++i) x[i] = last_[(heard_ + i) % size] * bell(i, size);
    fourier_(x);
    // Nothing at all comes while the sound begins. Noise after it would look like signals.
    if (std::all_of(x.begin(), x.end(), [](Complex c) { return std::norm(c) < 1e-12f; })) {
        looks_ = 0;
        return;
    }
    looks_ = std::min(looks_ + 1, most_looks);
    const float part = 1 / static_cast<float>(looks_);
    for (size_t i = 0; i < size / 2; ++i) powers_[i] += (std::norm(x[i]) - powers_[i]) * part;
}

// The power without a signal: what most of the band around it is below.
float Shapes::usual(int bin) const {
    const int wide = static_cast<int>(std::max(500.f, 2 * width_) / bin_hz);
    std::vector<float> around;
    for (int k = std::max(low, bin - wide); k < std::min(high, bin + wide); k += 2)
        around.push_back(powers_[static_cast<size_t>(k)]);
    const auto third = around.begin() + static_cast<long>(around.size() / 3);
    std::nth_element(around.begin(), third, around.end());
    return *third * 1.15f;
}

float Shapes::mean(float hz, float half_hz) const {
    const long from = std::max(1l, std::lround((hz - half_hz) / bin_hz));
    const long to = std::min(static_cast<long>(size / 2 - 1), std::lround((hz + half_hz) / bin_hz));
    float sum = 0;
    for (long k = from; k <= to; ++k) sum += powers_[static_cast<size_t>(k)];
    return sum / static_cast<float>(to - from + 1);
}

float Shapes::fits(int bin) const {
    const float hz = static_cast<float>(bin) * bin_hz;
    if (psk_) return mean(hz, .5f * width_) / usual(bin);
    const float weaker = std::min(mean(hz + width_ / 2, .4f * baud_), mean(hz - width_ / 2, .4f * baud_));
    return weaker > 1.3f * mean(hz, .2f * width_) ? weaker / usual(bin) : 0;
}

// The middle of a hump, or 0 when most of it is one line: that's a carrier.
float Shapes::middle(int bin) const {
    const float noise = usual(bin);
    const auto over = [&](int k) { return std::max(0.f, powers_[static_cast<size_t>(k)] - noise); };
    const int reach = static_cast<int>(width_ / bin_hz);
    float sum = 0, place = 0, line = 0;
    for (int k = bin - reach; k <= bin + reach; ++k) {
        sum += over(k);
        place += over(k) * static_cast<float>(k);
        line = std::max(line, over(k - 1) + over(k) + over(k + 1));
    }
    return line > .7f * sum ? 0 : place / sum * bin_hz;
}

std::vector<float> Shapes::now() const {
    if (looks_ < first_looks) return {};
    // Noise isn't smooth yet in the first seconds, so a signal has to stand out more.
    const float enough =
        1 + (needed - 1) * std::sqrt(static_cast<float>(most_looks) / static_cast<float>(looks_));
    std::vector<float> fit;
    for (int k = low; k < high; ++k) fit.push_back(fits(k));
    const auto count = static_cast<int>(fit.size());
    const int apart = static_cast<int>((psk_ ? .9f : .7f) * width_ / bin_hz);
    struct Place {
        float fit, hz;
    };
    std::vector<Place> places;
    for (int i = 0; i < count; ++i) {
        const float here = fit[static_cast<size_t>(i)];
        if (here < enough) continue;
        const auto from = fit.begin() + std::max(0, i - apart);
        const auto to = fit.begin() + std::min(count, i + apart + 1);
        if (std::max_element(from, to) != fit.begin() + i) continue;  // the best one around, and the first
        const float hz = psk_ ? middle(low + i) : static_cast<float>(low + i) * bin_hz;
        if (hz > 0) places.push_back({here, hz});
    }
    // The upper tone of one signal and the lower tone of the next aren't one more.
    std::stable_sort(places.begin(), places.end(), [](Place a, Place b) { return a.fit > b.fit; });
    std::vector<float> found;
    for (const Place& p : places)
        if (psk_ || std::none_of(found.begin(), found.end(),
                                 [&](float hz) { return std::fabs(std::fabs(p.hz - hz) - width_) < baud_; }))
            found.push_back(p.hz);
    std::sort(found.begin(), found.end());
    return found;
}
}  // namespace ox::digital::text
