#include "guard.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>

#include "callsigns.hpp"
#include "common/morse.hpp"

namespace ox::morse {
namespace {
// The limits were set on one half of the sounds it was tried with, 8 hours without Morse and 2 with, and hold
// on the other half.
constexpr float most_uneven = 1.6f, shortest_dot_s = 0.022f, longest_dot_s = 0.2f;
constexpr float least_turns = -0.2f, most_together = 0.25f;
// PSK31 goes to both sides of its tone each time it turns over, which is where it looks as if it were keyed.
// Morse got to -0.16 there and PSK31 began at -0.45.
constexpr float least_beside = -0.3f;
// How much has to speak for Morse: each dot or dash counts for what its letters fit better than by chance.
// Eight that fit well are enough, "CQ". Below 9 and above 24 words a minute it's more often something else:
// one tone of RTTY, whose bits are as long as such dots, goes a long way to look like Morse. Half of it is
// enough when it's likely anyway.
bool enough(int elements, float fits, float dot_s, bool likely) {
    const float by_chance = dot_s < 0.036f ? 0.6f : dot_s < 0.05f ? 0.5f : 0.4f;
    const float wanted = dot_s < 0.05f ? 8 : dot_s > 0.13f ? 5 : 4;
    return static_cast<float>(elements) * (fits - by_chance) >= (likely ? wanted / 2 : wanted);
}

const char* code(char letter) {
    const MorseSign* s = morse_at({&letter, 1});
    return s ? s->code : "";
}
// In dots, from the first mark to the end of the last.
int length(char letter) {
    int dots = -1;
    for (const char* c = code(letter); *c; ++c) dots += *c == '.' ? 2 : 4;
    return dots;
}

double middle(std::vector<double> v) {
    std::nth_element(v.begin(), v.begin() + static_cast<long>(v.size() / 2), v.end());
    return v[v.size() / 2];
}

// How loud a tone is: 40 ms of sound every 10 ms.
constexpr int size = 160, hop = 40;
constexpr double middle_s = size / 2. / rate;  // of a row, after its beginning

std::vector<float> power(std::span<const float> sound, float hz) {
    std::array<float, size> re, im;
    for (size_t i = 0; i < size; ++i) {
        const float turn = 2 * static_cast<float>(M_PI) * static_cast<float>(i);
        const float window = 0.5f - 0.5f * std::cos(turn / size);
        re[i] = window * std::cos(turn * hz / rate);
        im[i] = window * std::sin(turn * hz / rate);
    }
    std::vector<float> rows((sound.size() - size) / hop + 1);
    for (size_t r = 0; r < rows.size(); ++r) {
        float a = 0, b = 0;
        for (size_t i = 0; i < size; ++i) {
            a += sound[r * hop + i] * re[i];
            b += sound[r * hop + i] * im[i];
        }
        rows[r] = a * a + b * b;
    }
    return rows;
}
void add(std::vector<float>& to, const std::vector<float>& power) {
    to.resize(power.size());
    for (size_t r = 0; r < power.size(); ++r) to[r] += power[r];
}
std::vector<float> root(std::vector<float> v) {
    for (float& x : v) x = std::sqrt(x);
    return v;
}

struct Spread {
    float mean, deviation;
};
Spread spread(std::span<const float> v) {
    float sum = 0, squares = 0;
    for (float x : v) sum += x;
    const float mean = sum / static_cast<float>(v.size());
    for (float x : v) squares += (x - mean) * (x - mean);
    return {mean, std::sqrt(squares / static_cast<float>(v.size()))};
}
// 1 when both rise and fall together, -1 when they take turns, 0 when they have nothing to do with each
// other.
float alike(std::span<const float> a, std::span<const float> b) {
    const Spread sa = spread(a), sb = spread(b);
    float sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += (a[i] - sa.mean) * (b[i] - sb.mean);
    const float both = sa.deviation * sb.deviation * static_cast<float>(a.size());
    return both > 0 ? sum / both : 0;
}

// How much of a mark that began this long ago is inside a window of 1, whose middle is now.
float begun(float ago) {
    if (ago <= -0.5f) return 0;
    if (ago >= 0.5f) return 1;
    return 0.5f + ago + std::sin(2 * static_cast<float>(M_PI) * ago) / (2 * static_cast<float>(M_PI));
}

// One way of keying a letter: how loud each row would be, 0 to 1. end and dot in rows, dash in dots.
void key(const char* code, float end, float dot, float dash, int first, std::span<float> rows) {
    constexpr float window = static_cast<float>(size) / hop;
    std::fill(rows.begin(), rows.end(), 0.f);
    for (const char* e = code + std::strlen(code); e-- != code;) {
        const float start = end - (*e == '.' ? 1 : dash) * dot;
        for (size_t r = 0; r < rows.size(); ++r) {
            const float now = static_cast<float>(first + static_cast<int>(r));
            rows[r] += begun((now - start) / window) - begun((now - end) / window);
        }
        end = start - dot;
    }
}

// The loudness these letters would have, each keyed the way that fits best what was heard: people lean on
// their dashes and don't keep the pauses. begin: the moment of the first row.
std::vector<float> keyed(std::span<const Letter> letters, std::span<const double> dots, double begin_s,
                         std::span<const float> heard) {
    constexpr float row_s = static_cast<float>(hop) / rate;
    const int rows = static_cast<int>(heard.size());
    std::vector<float> all(heard.size()), way, best;
    for (size_t i = 0; i < letters.size(); ++i) {
        const float dot = static_cast<float>(dots[i]) / row_s;
        const float at = static_cast<float>(letters[i].at - begin_s) / row_s - dot;
        const char* c = code(letters[i].text);
        const int from =
            std::max(0, static_cast<int>(at - (static_cast<float>(length(letters[i].text)) + 2) * dot));
        const int to = std::min(rows, static_cast<int>(at + 1.5f * dot) + 1);
        if (to - from < 4) continue;
        const std::span<const float> here =
            heard.subspan(static_cast<size_t>(from), static_cast<size_t>(to - from));
        way.resize(here.size());
        float most = -1;
        for (const float dash : {3.f, 4.f})
            for (const float scale : {0.8f, 0.9f, 1.f, 1.1f})
                for (float later = -1; later <= 1; later += 0.25f) {
                    key(c, at + later * dot, scale * dot, dash, from, way);
                    if (const float m = alike(here, way); m > most) {
                        most = m;
                        best = way;
                    }
                }
        for (size_t r = 0; r < best.size(); ++r) all[static_cast<size_t>(from) + r] += best[r];
    }
    return all;
}
}  // namespace

std::vector<double> dots_s(std::span<const Letter> letters) {
    std::vector<double> dots;
    const Letter* before = nullptr;
    int gap = 3;
    for (const Letter& l : letters) {
        if (l.text == ' ') {
            gap = 7;
            continue;
        }
        if (before) dots.push_back((l.at - before->at) / (length(l.text) + gap));
        before = &l;
        gap = 3;
    }
    return dots;
}

Proof prove(std::span<const Letter> all, std::span<const float> sound, double from_s, float tone_hz,
            bool known) {
    Proof p;
    // The last letters that come in one rhythm.
    const std::vector<double> dots = dots_s(all);
    std::vector<Letter> letters;
    std::copy_if(all.begin(), all.end(), std::back_inserter(letters),
                 [](const Letter& l) { return l.text != ' '; });
    double least = 1e9, most = 0;
    size_t n = 0;
    for (size_t k = dots.size(); k-- > 0;) {
        least = std::min(least, dots[k]);
        most = std::max(most, dots[k]);
        if (least <= 0 || most > most_uneven * least) break;
        p.uneven = static_cast<float>(most / least);
        n = dots.size() - k + 1;
    }
    if (n < 2) return p;
    p.letters = static_cast<int>(n);
    // From somebody who was just read, as an answer can be "TU". And with a callsign, which other signals
    // rarely make.
    std::string text;
    for (const Letter& l : all) text += l.text;
    const bool likely = known || !calls_in({text}).empty();
    const std::span<const Letter> last = std::span(letters).last(n);
    for (const Letter& l : last) p.elements += static_cast<int>(std::strlen(code(l.text)));
    // Each letter's own dot: the middle one of those around it, as people don't keep one speed.
    std::vector<double> own;
    const std::vector<double> between(dots.end() - static_cast<long>(n - 1), dots.end());
    for (size_t i = 0; i < n; ++i) {
        std::vector<double> near;
        for (size_t k = i > 1 ? i - 2 : 0; k <= std::min(i, n - 2); ++k) near.push_back(between[k]);
        own.push_back(middle(near));
    }
    p.dot_s = static_cast<float>(middle(own));

    // Ticks and pulses read as E, I and S: there has to be a dash, and a letter of some length.
    const auto has = [&](auto fits) {
        return std::any_of(last.begin(), last.end(),
                           [&](const Letter& l) { return fits(std::string_view(code(l.text))); });
    };
    if (!has([](std::string_view c) { return c.find('-') != c.npos; }) ||
        !has([](std::string_view c) { return c.find('.') != c.npos; }) ||
        !has([](std::string_view c) { return c.size() >= 3; }) || 5 * n < 3 * letters.size() ||
        p.dot_s < shortest_dot_s || p.dot_s > longest_dot_s || !enough(p.elements, 1, p.dot_s, likely))
        return p;

    const double start = last[0].at - (length(last[0].text) + 3) * own[0],
                 end = last.back().at + 0.3 * own.back();
    const long a = std::max(0L, std::lround((start - from_s) * rate));
    const long b = std::min(static_cast<long>(sound.size()), std::lround((end - from_s) * rate) + size / 2);
    if (b - a < rate / 4) return p;
    sound = sound.subspan(static_cast<size_t>(a), static_cast<size_t>(b - a));

    // The tone with 50 Hz to both sides, so that one that wanders doesn't look like one that is keyed.
    std::vector<float> around = power(sound, tone_hz), sides;
    const float own_deviation = spread(root(around)).deviation;
    for (const float beside : {-50.f, 50.f}) add(sides, power(sound, tone_hz + beside));
    for (const float beside : {-25.f, 25.f}) add(around, power(sound, tone_hz + beside));
    add(around, sides);
    around = root(around);
    const std::vector<float> marks =
        keyed(last, own, from_s + static_cast<double>(a) / rate + middle_s, around);
    p.fits = alike(around, marks);
    if (!enough(p.elements, p.fits, p.dot_s, likely)) return p;
    p.beside = alike(root(sides), marks);

    std::vector<float> others;  // all of them together, for one that jumps to a different place every time
    for (float beside = -900; beside <= 900; beside += 50) {
        if (std::fabs(beside) < 75 || tone_hz + beside < 300 || tone_hz + beside > 1200) continue;
        const std::vector<float> other = power(sound, tone_hz + beside);
        const std::vector<float> loud = root(other);
        if (spread(loud).deviation < 0.3f * own_deviation) continue;
        const float m = alike(loud, marks);
        p.turns = std::min(p.turns, m);
        p.together = std::max(p.together, m);
        add(others, other);
    }
    if (!others.empty()) p.turns = std::min(p.turns, alike(root(others), marks));
    p.morse = p.turns >= least_turns && p.beside >= least_beside && p.together <= most_together;
    return p;
}
}  // namespace ox::morse
