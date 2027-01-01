#include "own_key.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "common/morse.hpp"
#include "finder.hpp"

namespace ox::morse {
namespace {
constexpr double look_ms = 8;
constexpr float pi = static_cast<float>(M_PI);
// How much of the sound has to be the tone. At the edge of a mark it's less, so a mark begins with more.
constexpr float begins_only = 0.9f, goes_on_only = 0.5f;
constexpr int begins_pieces = 5;
// A station as loud as this isn't our own key. It was measured up to 10 dB over what it should be.
constexpr float over_db = 16, under_db = 20;
constexpr float silence = 2e-10f;  // the receiver taken away: -97 dB
constexpr float half = 0.25f;      // of the strength, as power
constexpr double long_after_ms = 60'000;

float power(float db) {
    return std::pow(10.f, db / 10);
}
}  // namespace

void OwnKey::tone(float hz, int volume) {
    step_ = 2 * pi * hz / rate;
    const float db = -96.8f + 0.77f * static_cast<float>(std::clamp(volume, 0, 100) * 63 / 100);
    strongest_ = power(db + over_db);
    weakest_ = power(db - under_db);
}

void OwnKey::drop() {
    on_ = down_ = false;
    only_ = 0;
    peak_ = 0;
    timing_.forget_key();
    code_.clear();
}

void OwnKey::on(bool on) {
    if (on == on_) return;
    if (!on) {
        const double now = static_cast<double>(n_) * piece_ms;
        if (down_) edge(false, now);
        timing_.time_is(now + long_after_ms, signs_);
        say();
        return drop();
    }
    drop();
    on_ = true;
    const uint64_t kept = std::min<uint64_t>(n_, past), now = n_;
    uint64_t from = now;
    while (now - from < kept && (heard_[(from - 1) % past].only || heard_[(from - 1) % past].quiet)) --from;
    for (n_ = from; n_ < now;) {
        ++n_;
        count(heard_[(n_ - 1) % past]);
    }
}

void OwnKey::hear(std::span<const float> sound) {
    for (const float x : sound) {
        Sum& s = sums_[static_cast<size_t>(sum_)];
        const float cosine = std::cos(turn_), sine = std::sin(turn_);
        s.cos += x * cosine;
        s.sin += x * sine;
        s.power += x * x;
        s.sound += x;
        s.cosine += cosine;
        s.sine += sine;
        turn_ = std::fmod(turn_ + step_, 2 * pi);
        if (++in_sum_ < hop) continue;
        in_sum_ = 0;
        const Piece p = look();
        heard_[n_++ % past] = p;
        if (on_) count(p);
        sum_ = (sum_ + 1) % pieces;
        sums_[static_cast<size_t>(sum_)] = {};
    }
}

OwnKey::Piece OwnKey::look() const {
    constexpr float n = hop * pieces;
    Sum all;
    for (const Sum& s : sums_) {
        all.cos += s.cos, all.sin += s.sin, all.power += s.power;
        all.sound += s.sound, all.cosine += s.cosine, all.sine += s.sine;
    }
    // Without what the sound card adds to every sample. No filter for that: it would still ring with the
    // band, which is a hundred times louder, when the first mark begins.
    const float added = all.sound / n;
    const float cos = all.cos - added * all.cosine, sin = all.sin - added * all.sine;
    const float tone = 2 * (cos * cos + sin * sin) / (n * n), whole = all.power / n - added * added;
    return {tone, tone > begins_only * whole && tone > weakest_ && tone < strongest_, whole < silence};
}

void OwnKey::count(const Piece& p) {
    const double now = static_cast<double>(n_) * piece_ms;
    only_ = p.only ? only_ + 1 : 0;
    if (!down_ && only_ >= begins_pieces) {
        peak_ = p.power;
        // The first of them was nine tenths inside the mark.
        edge(true, now - (begins_pieces - 1) * piece_ms - begins_only * look_ms);
    } else if (down_) {
        peak_ = std::max(peak_, p.power);
        if (p.power < half * peak_ || (!p.only && p.power > strongest_)) edge(false, now - look_ms / 2);
    }
    if (!down_ && !only_) {
        timing_.time_is(now - begins_pieces * piece_ms - look_ms, signs_);
        say();
    }
}

void OwnKey::edge(bool down, double at_ms) {
    if (down) down_at_ = n_;
    down_ = down;
    timing_.edge(down, at_ms, signs_);
    say();
}

void OwnKey::say() {
    for (const Sign s : std::exchange(signs_, {})) {
        if (s == Sign::dot || s == Sign::dash) {
            if (code_.size() < 20) code_ += s == Sign::dot ? '.' : '-';
        } else if (s == Sign::letter_ends) {
            const std::string code = std::exchange(code_, {});
            const auto signs = morse_signs();
            const auto sign =
                std::find_if(signs.begin(), signs.end(), [&](const auto& m) { return m.code == code; });
            told_(sign == signs.end() ? "<?>" : sign->text);
        } else {
            told_(" ");
        }
    }
}
}  // namespace ox::morse
