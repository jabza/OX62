// The order of a transmission is from OpenX6X00 (LGPL-2.1-or-later): src/rtty_tx.c.
#include <algorithm>
#include <cmath>

#include "text_sender.hpp"

namespace ox::digital::text {
namespace {
constexpr float rests_s = .5f;   // on the mark, so that a receiver finds it
constexpr int shifts_first = 3;  // and so that it finds where a letter begins
constexpr float stop_bits = 1.5f, last_bits = 3;
constexpr double soft = .005 * rate;  // samples in which it rises and falls
constexpr double glide =
    16;  // so much of a bit's length the tone takes to change: a hard step is heard beside it

class Tones {
public:
    explicit Tones(const RttyKind& kind)
        : bit_(rate / static_cast<double>(kind.baud)),
          mark_(sent_mark_hz + kind.shift_hz / 2.),
          space_(sent_mark_hz - kind.shift_hz / 2.),
          part_(1 - std::exp(-glide / bit_)),
          towards_(mark_),
          hz_(mark_) {}

    void tone(bool mark, double bits) {
        end_ += bits * bit_;
        while (static_cast<double>(sound_.size()) < end_) {
            towards_ += part_ * ((mark ? mark_ : space_) - towards_);
            hz_ += part_ * (towards_ - hz_);
            turns_ += hz_ / rate;
            sound_.push_back(static_cast<float>(std::sin(2 * M_PI * turns_)));
        }
    }
    void letter(int code) {
        tone(false, 1);
        for (int bit = 0; bit < 5; ++bit) tone(code >> bit & 1, 1);
        tone(true, stop_bits);
    }
    double seconds() const { return end_ / rate; }

    std::vector<float> all() {
        for (size_t i = 0; i < static_cast<size_t>(soft); ++i) {
            const auto part = static_cast<float>(.5 - .5 * std::cos(M_PI * static_cast<double>(i) / soft));
            sound_[i] *= part;
            sound_[sound_.size() - 1 - i] *= part;
        }
        return std::move(sound_);
    }

private:
    double bit_, mark_, space_, part_, towards_, hz_, turns_ = 0, end_ = 0;
    std::vector<float> sound_;
};

// A hyphen between two words costs two shifts and says nothing.
std::string without_dashes(std::string text) {
    for (size_t at; (at = text.find(" - ")) != text.npos;) text.erase(at, 2);
    return text;
}
}  // namespace

Typed rtty_sound(const RttyKind& kind, const std::string& text) {
    const teletype::Coded coded = teletype::coded(without_dashes(text), kind.weather);
    Typed typed{{coded.text, {}}, {}};
    if (coded.text.empty()) return typed;
    Tones tones(kind);
    tones.tone(true, rests_s * kind.baud);
    for (int i = 0; i < shifts_first; ++i) tones.letter(teletype::to_letters);
    tones.letter(teletype::carriage_return);
    tones.letter(teletype::new_line);
    for (const auto& codes : coded.codes) {
        for (const int code : codes) tones.letter(code);
        typed.out_at.push_back(tones.seconds());
    }
    tones.tone(true, last_bits);
    typed.wave.samples = tones.all();
    return typed;
}
}  // namespace ox::digital::text
