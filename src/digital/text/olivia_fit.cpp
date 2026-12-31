#include "olivia_fit.hpp"

#include "olivia_tones.hpp"

namespace ox::digital::text {
void OliviaFit::bits(const float* powers, const float* usual, float* out) const {
    float sum = 1e-30f;
    std::fill(out, out + bits_, 0.f);
    for (size_t tone = 0; tone < tones_; ++tone) {
        const size_t at = tone * OliviaTones::steps;
        const float over = powers[at] / usual[at], v = over * over;
        sum += v;
        const int code = olivia::bits_of(static_cast<int>(tone));
        for (int bit = 0; bit < bits_; ++bit) out[bit] += code >> bit & 1 ? -v : v;
    }
    for (int bit = 0; bit < bits_; ++bit) out[bit] /= sum;
}
}  // namespace ox::digital::text
