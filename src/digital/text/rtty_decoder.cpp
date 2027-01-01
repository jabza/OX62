#include "rtty_decoder.hpp"

#include <algorithm>
#include <cmath>

#include "english.hpp"

namespace ox::digital::text {
namespace {
// Found by trying, on made-up signals in noise and fading.
constexpr int settled = 170;  // steps until a letter is given: what comes after it can still change it
constexpr int around = 110;   // steps to both sides, over which a tone's strength is taken
constexpr float usual_counts = .8f;
constexpr float readable = .58f;
constexpr float tones_over_noise = 2;

std::array<float, 32> usual_letters(bool figures, bool weather) {
    std::array<float, 32> share{};
    float sum = 0;
    for (int code = 0; code < 32; ++code) {
        const char c = teletype::character(code, figures, weather);
        float& s = share[static_cast<size_t>(code)];
        s = capital(c)                                                 ? .72f * how_usual(c, .4f)
            : digit(c)                                                 ? .06f
            : c == ' '                                                 ? .16f
            : code == teletype::to_letters                             ? (figures ? .1f : .02f)
            : code == teletype::to_figures                             ? .03f
            : c == '\n' || c == '\r'                                   ? .015f
            : c == '.' || c == ',' || c == '/' || c == '-' || c == '?' ? .02f
                                                                       : .004f;
        sum += s;
    }
    for (float& s : share) s = std::log(s / sum);
    return share;
}
}  // namespace

RttyDecoder::RttyDecoder(const RttyKind& kind, float middle_hz, Found found)
    : found_(std::move(found)),
      weather_(kind.weather),
      baud_(kind.baud),
      usual_{usual_letters(false, weather_), usual_letters(true, weather_)},
      tones_(kind, middle_hz, [this](const RttyTones::Bit& b) { hear(b); }) {}

void RttyDecoder::hear(const RttyTones::Bit& bit) {
    Step& s = at(now_);
    s.heard = bit;
    if (now_ == 0) {
        noise_ = mark_ = space_ = (bit.mark + bit.space) / 2;
        // It began where a signal is thought to be. In the noise before it the tones would only stray.
        good_ = static_cast<int64_t>(2 * steps * baud_);
    }
    // Each tone against its own usual strength, as one of them often fades alone.
    const float more = (bit.mark * mark_ - bit.space * space_) / (noise_ * (mark_ + space_) + 1e-20f);
    s.is_mark = 1 / (1 + std::exp(-std::clamp(more, -20.f, 20.f)));
    const float other = s.is_mark * bit.space + (1 - s.is_mark) * bit.mark;
    noise_ += (other - noise_) / (steps * 40);
    mark_ += s.is_mark * (bit.mark - mark_) / (steps * 10);
    space_ += (1 - s.is_mark) * (bit.space - space_) / (steps * 10);
    ++now_;
    tones_.look_around(static_cast<double>(now_ - good_) >= 3 * steps * baud_);
    if (now_ > around) weigh(now_ - 1 - around);
}

// How much more likely mark is than space at step k, and with it the best rows that end there.
void RttyDecoder::weigh(int64_t k) {
    float marks = .5f, spaces = .5f, mark = .5f * noise_, space = .5f * noise_;
    for (int64_t i = std::max<int64_t>(0, k - around); i <= k + around; i += 2) {
        const Step& s = at(i);
        marks += s.is_mark;
        mark += s.is_mark * s.heard.mark;
        spaces += 1 - s.is_mark;
        space += (1 - s.is_mark) * s.heard.space;
    }
    const float noise = noise_ + 1e-20f;
    mark = std::max(0.f, mark / marks - noise);
    space = std::max(0.f, space / spaces - noise);
    Step& s = at(k);
    const auto likely = [&](float strength, float heard) {
        return log_bessel(2 * std::sqrt(strength * heard) / noise) - strength / noise;
    };
    s.mark_over_space = likely(mark, s.heard.mark) - likely(space, s.heard.space);

    s.ways = {};
    if (k == 0) {
        s.ways[0][0].score = 0;
        s.ways[1][0].score = -3;
        return;
    }
    rest(k);
    if (k > letter_steps + steps)
        for (const int slip : {-1, 0, 1}) end_letter(k, slip);
    if (k % 64 == 0) keep_small(k);
    if (k % (2 * steps) == 0 && k > settled) give(k);
}

// The line stays at rest, or begins to.
void RttyDecoder::rest(int64_t k) {
    static const float begins = std::log(.03f);
    for (int figures = 0; figures < 2; ++figures) {
        const auto& before = at(k - 1).ways[static_cast<size_t>(figures)];
        Way& w = at(k).ways[static_cast<size_t>(figures)][0];
        w.any = true;
        w.from_end = before[1].score + begins > before[0].score;
        w.score = w.from_end ? before[1].score + begins : before[0].score;
    }
}

// Every letter that could end at step k, after every way that the row could have ended before it. The power
// over a bit is known at the bit's end.
void RttyDecoder::end_letter(int64_t k, int slip) {
    static const float at_once = std::log(.9f), after_rest = std::log(.02f);
    const int64_t begins = k - letter_steps + slip;
    const float start = -at(begins + steps).mark_over_space;
    std::array<float, 5> space;
    for (size_t bit = 0; bit < 5; ++bit)
        space[bit] = -at(begins + (static_cast<int>(bit) + 2) * steps).mark_over_space;
    // A stop bit is mark. It can only speak against the letter, not for it.
    const float stop =
        std::min(0.f, at(begins + 7 * steps).mark_over_space) + std::min(0.f, .5f * at(k).mark_over_space);
    for (const bool figures : {false, true}) {
        const auto& before = at(begins).ways[figures];
        const float end = before[1].score + at_once - (slip ? 2.5f : 0);
        const float idle = before[0].score + after_rest - (slip ? 20.f : 0);
        const float so_far = std::max(end, idle) + start + stop;
        if (so_far < -1e20f) continue;
        for (int code = 0; code < 32; ++code) {
            float score = so_far + usual_counts * usual_[figures][static_cast<size_t>(code)];
            for (size_t bit = 0; bit < 5; ++bit)
                if (!(code >> bit & 1)) score += space[bit];
            const bool then_figures = code == teletype::to_figures                              ? true
                                      : code == teletype::to_letters || code == teletype::space ? false
                                                                                                : figures;
            Way& w = at(k).ways[then_figures][1];
            if (score > w.score) w = {score, true, figures, end >= idle, slip, code};
        }
    }
}

// The scores grow for ever, so now and then the best is taken off all of them.
void RttyDecoder::keep_small(int64_t k) {
    float best = -1e30f;
    for (const auto& of : at(k).ways)
        for (const Way& w : of) best = std::max(best, w.score);
    for (int64_t i = std::max<int64_t>(0, k - letter_steps - 20); i <= k; ++i)
        for (auto& of : at(i).ways)
            for (Way& w : of) w.score -= best;
}

// Goes back along the best row, and gives the letters that are old enough.
void RttyDecoder::give(int64_t k) {
    bool figures = false, over = false;
    for (const bool f : {false, true})
        for (const bool o : {false, true})
            if (at(k).ways[f][o].score > at(k).ways[figures][over].score) figures = f, over = o;
    struct Ended {
        int64_t at;
        int code;
        bool figures;
    };
    std::vector<Ended> row;
    for (int64_t i = k; i > std::max<int64_t>(given_, 0) && k - i < kept - 600;) {
        const Way& w = at(i).ways[figures][over];
        if (!w.any) break;
        if (!over) {
            over = w.from_end;
            --i;
            continue;
        }
        row.push_back({i, w.code, w.from_figures});
        i -= letter_steps - w.slip;
        over = w.from_end;
        figures = w.from_figures;
    }
    for (auto l = row.rbegin(); l != row.rend() && l->at <= k - settled; ++l)
        if (l->at - given_ >= 5 * steps) give_letter(l->at, l->code, l->figures);
}

void RttyDecoder::give_letter(int64_t end, int code, bool figures) {
    given_ = end;
    follow(end);
    const char c = teletype::character(code, figures, weather_);
    if (!c) return;
    const int64_t until = end + settled - steps;
    // Morse on one of the tones would be read as letters.
    const float well = two_tones(until) ? heard(end - 5 * letter_steps, until) : 0;
    if (well >= readable) good_ = now_;
    found_({c, well, sure(end, code)});
}

void RttyDecoder::follow(int64_t end) {
    Complex turn = 0;
    float weight = 0;
    for (int bit = 1; bit <= 7; ++bit) {
        const Step& s = at(end - letter_steps + bit * steps);
        const Complex t = s.is_mark * s.heard.mark_turn + (1 - s.is_mark) * s.heard.space_turn;
        turn += t;
        weight += std::abs(t);
    }
    tones_.follow(turn, weight);
}

bool RttyDecoder::two_tones(int64_t to) const {
    float marks = 1, spaces = 1, mark = noise_, space = noise_;
    for (int64_t k = to; k > std::max<int64_t>(0, to - 1800); k -= 3) {
        const Step& s = at(k);
        marks += s.is_mark;
        mark += s.is_mark * s.heard.mark;
        spaces += 1 - s.is_mark;
        space += (1 - s.is_mark) * s.heard.space;
        // Both have to stand out of the noise, over the last second or over a longer time.
        const float needed = (k > to - 400 ? 1.25f : 1.f) * tones_over_noise * noise_;
        if ((to - k) % 360 == 357 && std::min(mark / marks, space / spaces) > needed) return true;
    }
    return false;
}

float RttyDecoder::heard(int64_t from, int64_t to) const {
    float apart = 0, all = 1e-20f;
    for (int64_t k = std::max<int64_t>(from, 0); k <= to; k += 3) {
        apart += std::fabs(at(k).heard.mark - at(k).heard.space);
        all += at(k).heard.mark + at(k).heard.space;
    }
    return apart / all;
}

float RttyDecoder::sure(int64_t end, int code) const {
    float fits = 0, all = 1e-20f, worst = 1;
    for (int bit = 0; bit < 7; ++bit) {  // the start bit, five of the letter, the stop bit
        const bool is_mark = bit == 6 || (bit && code >> (bit - 1) & 1);
        const RttyTones::Bit& b = at(end - letter_steps + (bit + 1) * steps).heard;
        const float right = is_mark ? b.mark - b.space : b.space - b.mark;
        fits += right;
        worst = std::min(worst, right / (b.mark + b.space + 2 * noise_ + 1e-20f));
        all += b.mark + b.space;
    }
    // One bit that faded away is enough to make another letter of it.
    return std::min(fits / all, .9f + worst);
}
}  // namespace ox::digital::text
