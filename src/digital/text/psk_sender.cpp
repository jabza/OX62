// The order of a transmission is from OpenX6X00 (LGPL-2.1-or-later): src/psk_tx.c.
#include <cmath>

#include "text_sender.hpp"
#include "varicode.hpp"

namespace ox::digital::text {
namespace {
constexpr double first_s = 1;  // of turning, so that a receiver finds where a bit begins
constexpr int last_bits = 16;  // of a bare carrier: that's how a receiver knows that it's over

class Bits {
public:
    explicit Bits(float baud) : length_(static_cast<size_t>(std::lround(rate / baud))) {}

    void code(std::string_view bits) {
        for (const char c : bits) one(c == '1');
    }
    // The carrier goes on for a 1, and for a 0 it fades out and comes back turned round.
    void one(bool on) {
        for (size_t i = 0; i < length_; ++i, ++now_) {
            const double shape =
                on ? 1 : std::cos(M_PI * static_cast<double>(i) / static_cast<double>(length_));
            sound_.push_back(static_cast<float>(
                sign_ * shape * std::sin(2 * M_PI * sent_mark_hz / rate * static_cast<double>(now_))));
        }
        if (!on) sign_ = -sign_;
    }
    double seconds() const { return static_cast<double>(now_) / rate; }

    // The first and the last bit rise and fall. Without that it would click beside the signal.
    std::vector<float> all() {
        for (size_t i = 0; i < length_; ++i) {
            const auto part = static_cast<float>(
                .5 - .5 * std::cos(M_PI * static_cast<double>(i) / static_cast<double>(length_)));
            sound_[i] *= part;
            sound_[sound_.size() - 1 - i] *= part;
        }
        return std::move(sound_);
    }

private:
    size_t length_, now_ = 0;
    double sign_ = 1;
    std::vector<float> sound_;
};
}  // namespace

Typed psk_sound(float baud, const std::string& text) {
    Typed typed;
    Bits bits(baud);
    bits.one(true);
    for (int i = 0; i < static_cast<int>(first_s * baud); ++i) bits.one(false);
    const auto letter = [&](char c) {
        bits.code(varicode[static_cast<size_t>(c)]);
        bits.code("00");
    };
    for (const char c : text) {
        if (c != '\n' && (c < ' ' || c > '~')) continue;
        if (c == '\n') letter('\r');
        letter(c);
        typed.wave.text += c;
        typed.out_at.push_back(bits.seconds());
    }
    for (int i = 0; i < last_bits; ++i) bits.one(true);
    typed.wave.samples = bits.all();
    return typed;
}
}  // namespace ox::digital::text
