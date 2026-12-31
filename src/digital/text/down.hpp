#pragma once
// The beginning of every decoder: cuts crackle down to the height of the noise, moves the signal to 0 Hz, and
// keeps the last samples, so that filters can be laid over them.
#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

#include "digital/reader.hpp"
#include "fourier.hpp"

namespace ox::digital::text {
class Down {
public:
    explicit Down(size_t longest_filter) : kept_(2 * longest_filter), size_(longest_filter) {}

    void add(float sample, double hz) {
        const float loud = std::fabs(sample);
        if (usual_ == 0) usual_ = loud;
        usual_ += (std::min(loud, 3 * usual_) - usual_) / (rate / 4);
        if (loud > most * usual_) sample *= most * usual_ / loud;
        phase_ -= hz / rate;
        phase_ -= std::floor(phase_);
        // Twice, so that the last ones always lie in one piece.
        kept_[at_] = kept_[at_ + size_] = turned(phase_) * sample;
        at_ = (at_ + 1) % size_;
    }
    // The filter over the newest samples.
    Complex through(std::span<const float> filter) const {
        const Complex* from = &kept_[at_ + size_ - filter.size()];
        Complex sum = 0;
        for (size_t i = 0; i < filter.size(); ++i) sum += filter[i] * from[i];
        return sum;
    }

private:
    static constexpr float most = 3.2f;
    std::vector<Complex> kept_;
    size_t size_, at_ = 0;
    float usual_ = 0;
    double phase_ = 0;
};

// Lets through what is nearer than hz to 0.
inline std::vector<float> low_pass(size_t size, double hz) {
    std::vector<float> filter(size);
    float sum = 0;
    for (size_t i = 0; i < size; ++i) {
        const double x = static_cast<double>(i) - static_cast<double>(size - 1) / 2;
        const double cut = 2 * hz / rate;
        const double window =
            .54 - .46 * std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(size - 1));
        filter[i] =
            static_cast<float>(window * (std::fabs(x) < 1e-9 ? cut : std::sin(M_PI * cut * x) / (M_PI * x)));
        sum += filter[i];
    }
    for (float& f : filter) f /= sum;
    return filter;
}

// The logarithm of the Bessel function I0, for how likely a tone is.
inline float log_bessel(float x) {
    return x < 1 ? x * x / 4 : x - .5f * std::log(6.2832f * x) + .02f + .13f / x;
}
}  // namespace ox::digital::text
