#include "psk_decoder.hpp"

#include <algorithm>
#include <cmath>

#include "varicode.hpp"

namespace ox::digital::text {
namespace {
// Found by trying, on made-up signals in noise and fading.
constexpr std::array<float, 3> follows = {.12f, .3f, .65f};  // each symbol: for slow and for quick fading
constexpr int rows_kept = 24;                                // of each speed
constexpr int settled = 32;                                  // symbols until a letter is given
constexpr float far_behind = 6;
constexpr float neighbour = 1.f / 6;  // how much of the symbols beside it the filter lets in
constexpr float readable = .42f;
constexpr float bare_carrier = 5.8f;  // how unlikely it is that one begins
}  // namespace

PskDecoder::PskDecoder(float baud, float middle_hz, Found found)
    : found_(std::move(found)), symbols_(baud, middle_hz, [this](Complex s) { hear(s); }) {
    for (size_t i = 0; i < speeds; ++i) {
        Row r;
        r.speed = i;
        rows_.push_back(r);
    }
}

void PskDecoder::hear(Complex symbol) {
    ++now_;
    if (now_ == 1) noise_.fill(std::norm(symbol) + 1e-20f);
    next_.clear();
    for (const Row& r : rows_) go_on(r, symbol);
    choose();
    learn();
    const size_t at = static_cast<size_t>(now_) % power_.size();
    power_[at] = std::norm(before_);
    right_[at] = power_[at] - rows_[0].missed;
    before_ = symbol;
    symbols_.makes_sense(foreseen(now_ - 40, now_) > readable);
    give();
    if (ended_.size() > 4000) forget();
}

// Both ways a row can go on. A symbol can only be judged when the next one is known, as each spills over into
// its neighbours. So the score is about the one before, and the newest only counts for which rows to keep.
void PskDecoder::go_on(const Row& row, Complex symbol) {
    const PskPlace& place = letters_.places[static_cast<size_t>(row.place)];
    const float noise = noise_[row.speed] + 1e-20f;
    for (const bool one : {false, true}) {
        if (place.next[one] < 0) continue;
        Row r = row;
        r.one = one;
        r.place = place.next[one];
        r.sign_before = row.sign;
        r.sign = one ? row.sign : -row.sign;
        const float expected = row.sign + neighbour * (row.sign_before + r.sign);
        const Complex off = before_ - row.signal * expected;
        r.missed = std::norm(off);
        r.signal += follows[row.speed] * off / expected;
        r.score += place.likely[row.capitals][one] - r.missed / noise - std::log(noise);
        const float next_off = std::norm(symbol - r.signal * (r.sign + neighbour * r.sign_before));
        r.promise = r.score - next_off / noise;
        if (!one && place.letter >= 0) {
            const auto c = static_cast<char>(place.letter);
            if (c >= 'A' && c <= 'Z') r.capitals = true;
            if (c >= 'a' && c <= 'z') r.capitals = false;
            ended_.push_back({c, now_, row.last});
            r.last = static_cast<int>(ended_.size()) - 1;
        }
        next_.push_back(r);
        if (one && row.place == 0) {
            r.place = letters_.carrier;
            r.score -= bare_carrier;
            r.promise -= bare_carrier;
            next_.push_back(r);
        }
    }
}

// The best rows of each speed. Of those that go on in the same way from here only the best is needed.
void PskDecoder::choose() {
    std::sort(next_.begin(), next_.end(), [](const Row& a, const Row& b) { return a.promise > b.promise; });
    rows_.clear();
    seen_.assign(letters_.places.size() * 4 * speeds, 0);
    std::array<int, speeds> kept{};
    for (const Row& r : next_) {
        if (kept[r.speed] >= rows_kept || r.promise < next_[0].promise - 40) continue;
        const auto same = (static_cast<size_t>(r.place) * 4 + r.one * 2 + r.capitals) * speeds + r.speed;
        if (seen_[same]) continue;
        seen_[same] = 1;
        rows_.push_back(r);
        ++kept[r.speed];
    }
    const float score = rows_[0].score, promise = rows_[0].promise;
    for (Row& r : rows_) {
        r.score -= score;
        r.promise -= promise;
    }
}

// Each speed measures the noise by its own best row. One that is far behind begins again from the best of
// all.
void PskDecoder::learn() {
    const Row best = rows_[0];
    for (size_t speed = 0; speed < speeds; ++speed) {
        const auto of_it = [&](const Row& r) { return r.speed == speed; };
        const auto own = std::find_if(rows_.begin(), rows_.end(), of_it);
        if (own != rows_.end()) {
            noise_[speed] += (own->missed - noise_[speed]) / 48;
            if (own->promise >= -far_behind) continue;
        }
        std::erase_if(rows_, of_it);
        Row r = best;
        r.speed = speed;
        r.score = r.promise = -far_behind;
        rows_.push_back(r);
        noise_[speed] = std::max(noise_[speed], noise_[best.speed]);
    }
}

// The first letter of a row that ended after this moment, or -1.
int PskDecoder::back_to(int letter, int64_t at) const {
    int first = -1;
    for (; letter >= 0 && ended_[static_cast<size_t>(letter)].at > at;
         letter = ended_[static_cast<size_t>(letter)].before)
        first = letter;
    return first;
}

void PskDecoder::give() {
    while (true) {
        const int first = back_to(rows_[0].last, given_);
        if (first < 0 || now_ - ended_[static_cast<size_t>(first)].at < settled) return;
        const Ended letter = ended_[static_cast<size_t>(first)];
        // What is shown can't be taken back, so rows with another letter there end here.
        const Row best = rows_[0];
        std::erase_if(rows_, [&](const Row& r) {
            int l = r.last;
            while (l >= 0 && ended_[static_cast<size_t>(l)].at > letter.at)
                l = ended_[static_cast<size_t>(l)].before;
            return l != first;
        });
        if (rows_.empty()) rows_.push_back(best);
        given_ = letter.at;
        give(letter);
    }
}

// The noise just before a loud signal and just after it can look like a letter. So can the bare carrier at
// its end: nine 1s are an exclamation mark.
void PskDecoder::give(const Ended& letter) {
    constexpr float far_below = .04f;
    const int64_t at = letter.at, newest = at + settled - 2;
    const auto bits = static_cast<int64_t>(varicode[static_cast<size_t>(letter.text)].size());
    const float after = mean_power(at + 1, newest);
    const float end = letter.text == '!' ? mean_power(newest - 8, newest) : after;
    const bool gone = end < far_below * mean_power(at - 40, at - 2);
    const bool first = mean_power(at - bits - 3, at - bits - 1) < far_below * after;
    const float heard = foreseen(at - 40, at + 24);
    found_({letter.text, steady(at - 40, at + 24, heard) ? heard : 0, gone ? 0 : foreseen(at - bits, at + 1),
            first});
}

// Throws away the letters that no row needs any more.
void PskDecoder::forget() {
    std::vector<Ended> letters;
    std::vector<int> moved(ended_.size(), -2);
    for (Row& r : rows_) r.last = keep(r.last, letters, moved);
    ended_.swap(letters);
}

int PskDecoder::keep(int letter, std::vector<Ended>& letters, std::vector<int>& moved) {
    if (letter < 0) return -1;
    const auto at = static_cast<size_t>(letter);
    if (ended_[at].at <= given_) return -1;
    if (moved[at] == -2) {
        const int before = keep(ended_[at].before, letters, moved);
        letters.push_back({ended_[at].text, ended_[at].at, before});
        moved[at] = static_cast<int>(letters.size()) - 1;
    }
    return moved[at];
}

float PskDecoder::foreseen(int64_t from, int64_t to) const {
    const auto size = static_cast<int64_t>(power_.size());
    float right = 0, all = 1e-20f;
    for (int64_t i = std::max({from, now_ - size + 1, int64_t{0}}); i <= std::min(to, now_); ++i) {
        right += right_[static_cast<size_t>(i % size)];
        all += power_[static_cast<size_t>(i % size)];
    }
    return right / all;
}

// Whether the symbols are nearly all as strong as those before them, less so when they are hardly out of the
// noise. Morse goes on and off, and so do two carriers that are 10 or 50 Hz apart, and those would be read as
// letters, too.
bool PskDecoder::steady(int64_t from, int64_t to, float heard) const {
    return alike(from, to, 1) > .75f && alike(from, to, 2) > .47f + .4f * heard;
}

// How alike the power of each symbol and that of the one so many before it are: 1 when all are the same.
float PskDecoder::alike(int64_t from, int64_t to, int64_t apart) const {
    const auto size = static_cast<int64_t>(power_.size());
    float same = 0, all = 1e-20f;
    for (int64_t i = std::max(from, apart); i <= std::min(to, now_); ++i) {
        const float one = power_[static_cast<size_t>((i - apart) % size)];
        const float other = power_[static_cast<size_t>(i % size)];
        same += std::sqrt(one * other);
        all += (one + other) / 2;
    }
    return same / all;
}

float PskDecoder::mean_power(int64_t from, int64_t to) const {
    const auto size = static_cast<int64_t>(power_.size());
    float sum = 0;
    from = std::max<int64_t>(from, 0);
    for (int64_t i = from; i <= to; ++i) sum += power_[static_cast<size_t>(i % size)];
    return sum / static_cast<float>(to - from + 1);
}
}  // namespace ox::digital::text
