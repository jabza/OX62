// The order of a transmission is from OpenX6X00 (LGPL-2.1-or-later): src/olivia_tx.c.
#include <algorithm>
#include <cmath>
#include <random>

#include "text_sender.hpp"

namespace ox::digital::text {
namespace {
constexpr int first_blocks = 4;         // empty, as a receiver needs a few to find where they begin
constexpr size_t between = 384;         // samples from tone to tone
constexpr size_t length = 4 * between;  // each fades in and out over its neighbours
static_assert(rate / olivia::baud == between);

// The tones for one block: which one for each of the 64 times.
std::array<int, olivia::block> tones_of(std::string_view letters, int tones) {
    std::array<int, olivia::block> bits{};
    const int count = olivia::bits(tones);
    for (size_t l = 0; l < static_cast<size_t>(count); ++l) {
        const auto letter = static_cast<size_t>(l < letters.size() ? letters[l] : '\0');
        olivia::Row row{};
        row[letter % olivia::block] = letter < olivia::block ? 1 : -1;
        olivia::from_rows(row);
        for (size_t i = 0; i < olivia::block; ++i)
            if ((row[i] < 0) != olivia::flipped(l, i)) bits[i] |= 1 << olivia::bit_at(l, i, count);
    }
    for (int& b : bits) b = olivia::tone_of(b);
    return bits;
}

class Tones {
public:
    explicit Tones(int count) : count_(count) {
        for (size_t i = 0; i < length; ++i) {
            const double a = 2 * M_PI * static_cast<double>(i) / static_cast<double>(length);
            shape_.push_back(1 - 2.1373197349 * std::cos(a) + 1.1207588117 * std::cos(2 * a) +
                             .0165609232 * std::cos(3 * a));
        }
    }
    void tone(int which) {
        const double hz = sent_mark_hz + (which - (count_ - 1) / 2.) * static_cast<double>(olivia::baud);
        sound_.resize(at_ + length);
        for (size_t i = 0; i < length; ++i)
            sound_[at_ + i] += static_cast<float>(
                shape_[i] * std::cos(2 * M_PI * (turns_ + hz / rate * static_cast<double>(i))));
        // Turned by a quarter, one way or the other, so that the same tone twice doesn't become a carrier.
        turns_ += hz / rate * static_cast<double>(between) + (random_() & 1 ? .25 : -.25);
        turns_ -= std::floor(turns_);
        at_ += between;
    }
    double seconds() const { return static_cast<double>(at_) / rate; }
    std::vector<float> all() {
        float top = 0;
        for (const float s : sound_) top = std::max(top, std::fabs(s));
        for (float& s : sound_) s /= top;
        return std::move(sound_);
    }

private:
    int count_;
    std::vector<double> shape_;
    std::vector<float> sound_;
    size_t at_ = 0;
    double turns_ = 0;
    std::minstd_rand random_{1};  // the same every time
};
}  // namespace

Typed olivia_sound(const OliviaKind& kind, const std::string& text) {
    Typed typed;
    for (const char c : text)
        if (c == '\n' || (c >= ' ' && c <= '~')) typed.wave.text += c;
    if (typed.wave.text.empty()) return typed;

    std::string letters = typed.wave.text;
    std::replace(letters.begin(), letters.end(), '\n', '\r');
    const auto in_block = static_cast<size_t>(olivia::bits(kind.tones));
    Tones tones(kind.tones);
    const auto block = [&](std::string_view l) {
        for (const int tone : tones_of(l, kind.tones)) tones.tone(tone);
    };
    for (int i = 0; i < first_blocks; ++i) block("");
    for (size_t at = 0; at < letters.size(); at += in_block) {
        const double begins = tones.seconds();
        block(std::string_view(letters).substr(at, in_block));
        // A block has all of its letters at once. Shown one after the other, it reads better.
        const double each = (tones.seconds() - begins) / static_cast<double>(in_block);
        for (size_t i = 1; i <= std::min(in_block, letters.size() - at); ++i)
            typed.out_at.push_back(begins + static_cast<double>(i) * each);
    }
    block("");
    typed.wave.samples = tones.all();
    return typed;
}
}  // namespace ox::digital::text
