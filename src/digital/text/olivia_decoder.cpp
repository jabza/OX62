#include "olivia_decoder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "olivia_block.hpp"

namespace ox::digital::text {
namespace {
// Found by trying, on made-up signals in noise and fading.
// How well a block fits: about 3 in noise.
constexpr float begins_at = 3.85f, begins_in_doubt = 3.2f, goes_on_at = 3, afterwards = 5;
constexpr float all_sure = .98f;  // its letters, on average
constexpr float letter_sure = .5f;
}  // namespace

OliviaDecoder::OliviaDecoder(const OliviaKind& kind, float middle_hz, Found found)
    : found_(std::move(found)),
      count_(kind.tones),
      wide_(static_cast<size_t>(OliviaTones::steps * kind.tones + 2 * margin)),
      middle_(middle_hz),
      fit_(kind.tones),
      powers_(kept * wide_),
      usual_(wide_),
      bits_(block * places * fit_.letters()),
      fits_(block * places),
      tones_(middle_hz, static_cast<int>(wide_), false, [this](std::span<const float> p) { hear(p); }) {}

float OliviaDecoder::hz() const {
    return middle_ + static_cast<float>((static_cast<double>(best_place_) - margin) * OliviaTones::step_hz);
}

const float* OliviaDecoder::powers(int64_t step) const {
    return &powers_[static_cast<size_t>((step + kept) % kept) * wide_];
}

void OliviaDecoder::hear(std::span<const float> powers) {
    std::copy(powers.begin(), powers.end(), &powers_[static_cast<size_t>(now_ % kept) * wide_]);
    const float part = std::max(1.f / static_cast<float>(now_ + 1), 1.f / block);
    for (size_t i = 0; i < wide_; ++i) usual_[i] += (powers[i] - usual_[i]) * part + 1e-20f;
    const auto phase = static_cast<size_t>(now_ % block);
    for (size_t place = 0; place < places; ++place)
        fit_.bits(&powers[place], &usual_[place], &bits_[(phase * places + place) * fit_.letters()]);
    if (now_ >= block) find(phase);
    ++now_;
    if (best_phase_ >= 0 && (now_ - 1 - best_phase_) % block == block / 2 && now_ > 2 * block)
        read(now_ - 1 - block / 2);
}

// Whether a block ends now, and at which place, by the last few blocks.
void OliviaDecoder::find(size_t phase) {
    float top = 0;
    size_t top_place = 0;
    const float part = now_ < 5 * block ? 1.f / static_cast<float>(now_ / block) : .25f;
    for (size_t place = 0; place < places; ++place) {
        const float now = fit_([&](size_t i) {
            const size_t step = (phase + block - OliviaTones::steps * (olivia::block - 1 - i)) % block;
            return &bits_[(step * places + place) * fit_.letters()];
        });
        float& fits = fits_[phase * places + place];
        fits += (now - fits) * part;
        if (fits > top) {
            top = fits;
            top_place = place;
        }
    }
    if (static_cast<int>(phase) != best_phase_ && top <= best_ * 1.02f) return;
    best_ = top;
    best_phase_ = static_cast<int>(phase);
    best_place_ = top_place;
}

// The blocks since the last one that was read, counted back from this one: where they begin moves a little
// now and then. The first time and after a pause it is five, for what was sent before the signal was found.
void OliviaDecoder::read(int64_t end) {
    if (best_ < (certain_ ? begins_at : begins_in_doubt) || std::llabs(end - read_) < block / 8) return;
    const bool begins = read_ < 0 || end - read_ > 7 * block;
    const int64_t blocks = begins ? 5 : std::max<int64_t>(1, (end - read_ + block / 8) / block);
    bool there = false;
    for (int64_t e = end - (blocks - 1) * block; e <= end; e += block)
        there = e >= block - OliviaTones::steps && read_one(e);
    read_ = end;
    if (there) return;
    // It has ended, or somebody talks over it. The next one may be a lot weaker, so how well this one fitted
    // doesn't count for much any more.
    for (float& fits : fits_) fits = std::min(fits, afterwards);
    best_ = std::min(best_, afterwards);
}

// False when there was nothing that is certain.
bool OliviaDecoder::read_one(int64_t end) {
    const auto at = [&](int64_t i) {
        return powers(std::min(end - OliviaTones::steps * (olivia::block - 1 - i), now_ - 1)) + best_place_;
    };
    std::array<std::array<float, olivia::most_letters>, olivia::block> bits;
    for (size_t i = 0; i < olivia::block; ++i)
        fit_.bits(at(static_cast<int64_t>(i)), &usual_[best_place_], bits[i].data());
    const float fit = fit_([&](size_t i) { return bits[i].data(); });
    if (fit < goes_on_at) return false;

    OliviaBlock b;
    b.tones = count_;
    for (size_t tone = 0; tone < static_cast<size_t>(count_); ++tone) {
        // The noise is what a tone has at half of the times, over the block and a little to both sides.
        std::array<float, olivia::block + 32> around;
        for (size_t i = 0; i < around.size(); ++i)
            around[i] = at(static_cast<int64_t>(i) - 16)[OliviaTones::steps * tone];
        for (size_t i = 0; i < olivia::block; ++i) b.power[i][tone] = around[i + 16];
        std::nth_element(around.begin(), around.begin() + around.size() / 2, around.end());
        b.noise[tone] = around[around.size() / 2] / .693f * (count_ > 8 ? .95f : .85f) + 1e-20f;
    }
    const auto letters = read_block(b);
    const auto count = fit_.letters();
    float sure = 0;
    for (size_t i = 0; i < count; ++i) sure += letters[i].sure / static_cast<float>(count);
    if (certain_ && sure < all_sure) return false;
    const float heard = std::min(1.f, (fit - goes_on_at) / 10);
    for (size_t i = 0; i < count; ++i)
        if (letters[i].sure >= letter_sure) found_({letters[i].text, heard, letters[i].sure});
    return true;
}
}  // namespace ox::digital::text
