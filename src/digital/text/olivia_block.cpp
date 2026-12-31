// The letters of a block are in the same tones, so what is known of one helps the others. They are read three
// times over, each time with what the others said, and with a better idea of the noise and the fading.
#include "olivia_block.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

#include "down.hpp"
#include "english.hpp"

namespace ox::digital::text {
namespace {
constexpr int rounds = 3;
constexpr size_t block = olivia::block;
using Bits = std::array<std::array<float, olivia::most_letters>, block>;  // [when][bit], above 0: a 0

float share(int c) {
    if (small(c)) return .35f * how_usual(static_cast<char>(c), 0);
    if (capital(c)) return .3f * how_usual(static_cast<char>(c), .4f);
    if (c == ' ') return .16f;
    if (c == 0) return .05f;
    if (digit(c)) return .009f;
    if (c == '.' || c == ',') return .008f;
    if (c == '\n' || c == '\r') return .006f;
    if (std::string_view("/?-:=!'\"()+").find(static_cast<char>(c)) != std::string_view::npos) return .001f;
    return c >= 32 && c < 127 ? 2e-4f : 2e-5f;
}

const std::array<float, 128>& usual() {
    static const auto all = [] {
        std::array<float, 128> logs;
        for (int c = 0; c < 128; ++c) logs[static_cast<size_t>(c)] = std::log(share(c));
        return logs;
    }();
    return all;
}

class Reading {
public:
    explicit Reading(const OliviaBlock& b)
        : power_(b.power),
          noise_(b.noise),
          tones_(static_cast<size_t>(b.tones)),
          bits_(static_cast<size_t>(olivia::bits(b.tones))) {
        float signal = 0;
        for (size_t tone = 0; tone < tones_; ++tone) {
            float sum = 0;
            for (const auto& at : power_) sum += at[tone];
            signal += std::max(0.f, sum / block - noise_[tone]);
        }
        std::vector<float> n(noise_.begin(), noise_.begin() + static_cast<long>(tones_));
        std::nth_element(n.begin(), n.begin() + static_cast<long>(tones_ / 2), n.end());
        strength_.fill(std::max(.5f * n[tones_ / 2], signal));
    }

    std::array<OliviaLetter, olivia::most_letters> letters() {
        std::array<OliviaLetter, olivia::most_letters> found{};
        for (int round = 0; round < rounds; ++round) {
            const Bits heard = bits();
            for (size_t letter = 0; letter < bits_; ++letter) found[letter] = read(letter, heard);
            learn();
        }
        return found;
    }

private:
    // How likely each bit is a 0 or a 1, by the tones alone, without what is known already.
    Bits bits() const {
        Bits heard{};
        for (size_t i = 0; i < block; ++i) {
            std::array<float, 32> likely;
            float top = -1e30f;
            for (size_t tone = 0; tone < tones_; ++tone) {
                likely[tone] = log_bessel(2 * std::sqrt(strength_[i] * power_[i][tone]) / noise_[tone]) -
                               strength_[i] / noise_[tone];
                for (size_t bit = 0; bit < bits_; ++bit)
                    likely[tone] += .5f * (is_one(tone, bit) ? -known_[i][bit] : known_[i][bit]);
                top = std::max(top, likely[tone]);
            }
            for (size_t bit = 0; bit < bits_; ++bit) {
                std::array<float, 2> of = {1e-20f, 1e-20f};
                for (size_t tone = 0; tone < tones_; ++tone)
                    of[is_one(tone, bit)] += std::exp(likely[tone] - top);
                heard[i][bit] = std::log(of[0] / of[1]) - known_[i][bit];
            }
        }
        return heard;
    }

    OliviaLetter read(size_t letter, const Bits& heard) {
        olivia::Row row;
        const auto bit = [&](size_t i) { return olivia::bit_at(letter, i, static_cast<int>(bits_)); };
        for (size_t i = 0; i < block; ++i)
            row[i] = olivia::flipped(letter, i) ? -heard[i][bit(i)] : heard[i][bit(i)];
        olivia::which_row(row);
        std::array<float, 128> likely;
        float top = -1e30f, sum = 0;
        size_t best = 0;
        for (size_t c = 0; c < 128; ++c) {
            likely[c] = .5f * (c < block ? row[c] : -row[c - block]) + usual()[c];
            if (likely[c] > top) {
                top = likely[c];
                best = c;
            }
        }
        for (float& l : likely) sum += l = std::exp(l - top);
        for (size_t c = 0; c < block; ++c) row[c] = (likely[c] - likely[c + block]) / sum;
        olivia::from_rows(row);
        for (size_t i = 0; i < block; ++i) {
            const float bit_is = 2 * std::atanh(std::clamp(row[i], -.95f, .95f));
            known_[i][bit(i)] = olivia::flipped(letter, i) ? -bit_is : bit_is;
        }
        return {static_cast<char>(best), 1 / sum};
    }

    // With the tones that must have been sent: the noise on all the others, and the strength from moment to
    // moment.
    void learn() {
        std::array<size_t, block> sent;
        std::array<float, 32> noise{}, times{};
        for (size_t i = 0; i < block; ++i) {
            int bits = 0;
            for (size_t bit = 0; bit < bits_; ++bit)
                if (known_[i][bit] < 0) bits |= 1 << bit;
            sent[i] = static_cast<size_t>(olivia::tone_of(bits));
            for (size_t tone = 0; tone < tones_; ++tone)
                if (tone != sent[i]) {
                    noise[tone] += power_[i][tone];
                    ++times[tone];
                }
        }
        float usual_noise = 0;
        for (size_t tone = 0; tone < tones_; ++tone) {
            noise_[tone] = (noise[tone] + 4 * noise_[tone]) / (times[tone] + 4) + 1e-20f;
            usual_noise += noise_[tone] / static_cast<float>(tones_);
        }
        for (size_t i = 0; i < block; ++i) {
            float sum = 0;
            const size_t from = i < 5 ? 0 : i - 5, to = std::min(block - 1, i + 5);
            for (size_t k = from; k <= to; ++k) sum += power_[k][sent[k]] - noise_[sent[k]];
            strength_[i] = std::max(.3f * usual_noise, sum / static_cast<float>(to - from + 1));
        }
    }

    static bool is_one(size_t tone, size_t bit) { return olivia::bits_of(static_cast<int>(tone)) >> bit & 1; }

    const std::array<std::array<float, 32>, block>& power_;
    std::array<float, 32> noise_;
    std::array<float, block> strength_;
    size_t tones_, bits_;
    Bits known_{};
};
}  // namespace

std::array<OliviaLetter, olivia::most_letters> read_block(const OliviaBlock& b) {
    return Reading(b).letters();
}
}  // namespace ox::digital::text
