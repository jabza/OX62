#include "navtex_letters.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace ox::digital {
namespace {
struct Code {
    uint8_t code;
    char letter, figure;
};
constexpr std::array<Code, 26> codes{{{0x71, 'A', '-'}, {0x27, 'B', '?'}, {0x5C, 'C', ':'},  {0x65, 'D', 0},
                                      {0x35, 'E', '3'}, {0x6C, 'F', 0},   {0x56, 'G', 0},    {0x4B, 'H', 0},
                                      {0x59, 'I', '8'}, {0x74, 'J', 0},   {0x3C, 'K', '('},  {0x53, 'L', ')'},
                                      {0x4E, 'M', '.'}, {0x4D, 'N', ','}, {0x47, 'O', '9'},  {0x5A, 'P', '0'},
                                      {0x3A, 'Q', '1'}, {0x55, 'R', '4'}, {0x69, 'S', '\''}, {0x17, 'T', '5'},
                                      {0x39, 'U', '7'}, {0x1E, 'V', '='}, {0x72, 'W', '2'},  {0x2E, 'X', '/'},
                                      {0x6A, 'Y', '6'}, {0x63, 'Z', '+'}}};
constexpr uint8_t line_start = 0x0F, line_feed = 0x1B, to_letters = 0x2D, to_figures = 0x36, space = 0x1D,
                  blank = 0x2B;
constexpr std::array<uint8_t, 6> controls{line_start, line_feed, to_letters, to_figures, space, blank};
constexpr uint8_t idle_1 = 0x78, idle_2 = 0x33;  // sent in turn while there is nothing to say

bool idle(uint8_t c) {
    return c == idle_1 || c == idle_2;
}

uint8_t mask(int i) {
    return static_cast<uint8_t>(1 << (6 - i));
}

bool real(uint8_t c) {
    return idle(c) || std::find(controls.begin(), controls.end(), c) != controls.end() ||
           std::any_of(codes.begin(), codes.end(), [c](const Code& k) { return k.code == c; });
}

uint8_t code_of(const Seven& s) {
    uint8_t c = 0;
    for (int i = 0; i < 7; ++i)
        if (s[static_cast<size_t>(i)] >= 0) c |= mask(i);
    return c;
}

// About 0 on noise and 1 for each letter that is there: how alike the two copies are, and how like a real
// letter their sum is.
float agreement(const Seven& a, const Seven& b) {
    float ab = 0, aa = 0, bb = 0, power = 0;
    Seven sum;
    for (size_t k = 0; k < 7; ++k) {
        ab += a[k] * b[k];
        aa += a[k] * a[k];
        bb += b[k] * b[k];
        sum[k] = a[k] + b[k];
        power += sum[k] * sum[k];
    }
    float best = -1e9f;
    const auto fit = [&](uint8_t code) {
        float s = 0;
        for (int k = 0; k < 7; ++k)
            s += code & mask(k) ? sum[static_cast<size_t>(k)] : -sum[static_cast<size_t>(k)];
        best = std::max(best, s);
    };
    for (const Code& c : codes) fit(c.code);
    for (const uint8_t c : controls) fit(c);
    return (ab / (std::sqrt(aa * bb) + 1e-12f) - 0.0026f) / 0.3793f +
           (best / (std::sqrt(7 * power) + 1e-12f) - 0.715f) / 0.1284f;
}

// The way that is one bit later, and one bit earlier.
std::array<int, 2> beside(int way) {
    const int half = way / 14 * 14, bit = way % 14 / 2, odd = way % 2;
    return {half + (bit == 6 ? 1 - odd : (bit + 1) * 2 + odd),
            half + (bit == 0 ? 12 + 1 - odd : (bit - 1) * 2 + odd)};
}
}  // namespace

// ---- One letter

char NavtexPair::read(const Seven& first, const Seven& second) {
    const char c = pick(first, second);
    if (c == '_') {
        // After a fade the way back to letters may have been lost.
        if (++unsure_ >= 2) letters_ = true;
    } else if (c) {
        unsure_ = 0;
    }
    return c;
}

char NavtexPair::pick(const Seven& a, const Seven& b) {
    const uint8_t first = code_of(a), second = code_of(b);
    if (idle(first) && idle(second)) return 0;
    Seven sum;
    for (size_t i = 0; i < 7; ++i) sum[i] = a[i] + b[i];
    const uint8_t both = code_of(sum);
    const int ones = std::popcount(both);
    if (ones == 4) return print(both);
    if (ones == 3 || ones == 5) {
        // The weakest bit that makes it a real letter is turned over.
        int weakest = -1;
        for (int i = 0; i < 7; ++i) {
            const bool is_one = both & mask(i);
            if (is_one != (ones == 5) || !real(both ^ mask(i))) continue;
            if (weakest < 0 ||
                std::abs(sum[static_cast<size_t>(i)]) < std::abs(sum[static_cast<size_t>(weakest)]))
                weakest = i;
        }
        if (weakest >= 0) return print(both ^ mask(weakest));
    }
    const bool first_good = std::popcount(first) == 4, second_good = std::popcount(second) == 4;
    if (first_good && second_good) return first == second ? print(first) : '_';
    return first_good ? print(first) : second_good ? print(second) : '_';
}

char NavtexPair::print(uint8_t code) {
    switch (code) {
        case to_letters:
        case to_figures:
            letters_ = code == to_letters;
            odd_ = 0;
            return 0;
        case line_start:
            return '\r';
        case line_feed:
            return '\n';
        case space:
            return ' ';
        case blank:
            return 0;
        default:
            break;
    }
    const auto c = std::find_if(codes.begin(), codes.end(), [code](const Code& k) { return k.code == code; });
    if (c == codes.end()) return '_';
    if (letters_) return c->letter;
    if (c->figure) return c->figure;
    // Two that have no figure: this is text, and the way back to letters was lost.
    if (++odd_ < 2) return '_';
    letters_ = true;
    return c->letter;
}

// ---- Where the letters begin

void NavtexLock::hear(float bit, std::vector<NavtexLetter>& out) {
    bits_.push_back(bit);
    ++count_;
    while (count_ >= 55 && (count_ - 55) / 14 + 1 > next_) step(next_++, out);
    if (bits_.size() <= 6000) return;
    bits_.erase(bits_.begin(), bits_.end() - 3000);
    base_ = count_ - 3000;
}

Seven NavtexLock::seven(int64_t at, int way) const {
    Seven out;
    const float sign = way < 14 ? 1.0f : -1.0f;
    for (size_t k = 0; k < 7; ++k) out[k] = sign * bits_[static_cast<size_t>(at - base_) + k];
    return out;
}

// How well each way agreed over the last so many letters. On noise it's about 0, one time in six over 1.
NavtexLock::Row NavtexLock::last(int letters) const {
    Row out{};
    const size_t n = std::min(rows_.size(), static_cast<size_t>(letters));
    for (size_t i = rows_.size() - n; i < rows_.size(); ++i)
        for (size_t w = 0; w < ways; ++w) out[w] += rows_[i][w];
    for (float& v : out) v /= 1.4168f * std::sqrt(static_cast<float>(letters));
    return out;
}

void NavtexLock::step(int64_t letter, std::vector<NavtexLetter>& out) {
    Row row{};
    for (int w = 0; w < ways; ++w) {
        const int64_t at = w % 14 / 2 + 7 * (2 * letter + (w % 2 == 0));
        row[static_cast<size_t>(w)] = agreement(seven(at, w), seven(at + 35, w));
    }
    if (rows_.size() == window) rows_.erase(rows_.begin());
    rows_.push_back(row);
    if (locked_) {
        read_on();
        let_out(letter, out);
    } else if (rows_.size() == window) {
        try_to_lock(letter);
    }
}

void NavtexLock::try_to_lock(int64_t letter) {
    const Row now = last(window);
    const auto top = std::max_element(now.begin(), now.end());
    float second = -1e9f;
    for (auto it = now.begin(); it != now.end(); ++it)
        if (it != top) second = std::max(second, *it);
    if (*top < 5 || *top - second < 1) return;
    locked_ = true;
    way_ = static_cast<int>(top - now.begin());
    beside_ = beside(way_);
    low_ = own_low_ = challenge_ = since_ = run_ = idle_ = 0;
    same_ = 0;
    idle_bits_.clear();
    pair_ = NavtexPair();
    queue_.clear();
    align(way_, std::max({(letter - window + 1 - 10) * 14, last_end_, base_}));
    read_on();
}

void NavtexLock::align(int way, int64_t from) {
    const int bit = way % 14 / 2;
    group_ = from <= bit ? 0 : (from - bit + 6) / 7;
    while (bit + 7 * group_ < base_) ++group_;
    start_ = bit + 7 * group_;
    done_ = 0;
}

void NavtexLock::read_on() {
    for (; start_ + 7 * done_ + 7 <= count_; ++done_) {
        if (done_ < 5 || (group_ + done_) % 2 != way_ % 2) continue;
        const int64_t at = start_ + 7 * done_;
        const Seven first = seven(at - 35, way_), second = seven(at, way_);
        if (idle_out_of_step(code_of(first), code_of(second), at)) continue;
        if (const char c = pair_.read(first, second)) wait(at + 7, c, at);
    }
}

// The idle signals, read out of step, look like one pair of letters again and again. Three in a row are
// thrown away, with what they printed.
bool NavtexLock::idle_out_of_step(uint8_t first, uint8_t second, int64_t at) {
    if (idle(first) && idle(second)) return false;
    const auto turned = [](uint8_t c, int k) { return static_cast<uint8_t>((c << k | c >> (7 - k)) & 0x7F); };
    const auto near = [](uint8_t a, uint8_t b) { return std::popcount(static_cast<uint8_t>(a ^ b)) <= 1; };
    bool like = false;
    for (int k = 1; k < 7; ++k) {
        like |= near(first, turned(idle_1, k)) && near(second, turned(idle_2, k));
        like |= near(first, turned(idle_2, k)) && near(second, turned(idle_1, k));
    }
    if (!like) {
        idle_ = 0;
        idle_bits_.clear();
        return false;
    }
    if (++idle_ < 3) {
        idle_bits_.push_back(at);
        return false;
    }
    std::erase_if(queue_, [&](const Waiting& w) {
        return std::find(idle_bits_.begin(), idle_bits_.end(), w.bit) != idle_bits_.end();
    });
    idle_bits_.clear();
    return true;
}

// Eight or more of one letter in a row is a carrier and not text.
void NavtexLock::wait(int64_t end, char letter, int64_t bit) {
    if (letter < 'A' || letter > 'Z') {
        run_ = 0;
        same_ = 0;
    } else if (same_ != letter) {
        same_ = letter;
        run_ = 1;
    } else if (++run_ >= 8) {
        while (!queue_.empty() && queue_.back().letter == letter) queue_.pop_back();
        return;
    }
    queue_.push_back({end, bit, letter});
}

void NavtexLock::let_out(int64_t letter, std::vector<NavtexLetter>& out) {
    follow(letter);
    const int64_t limit = 14 * (letter - 15) + 14;
    const Row now = last(30);
    const auto of = [&](int w) { return now[static_cast<size_t>(w)]; };
    low_ = std::max({of(way_), of(beside_[0]), of(beside_[1])}) < 1.5f ? low_ + 1 : 0;
    own_low_ = of(way_) < 1.5f ? own_low_ + 1 : 0;
    const auto until =
        std::find_if(queue_.begin(), queue_.end(), [&](const Waiting& w) { return w.end > limit; });
    for (auto it = queue_.begin(); it != until; ++it) out.push_back({it->letter, locks_});
    queue_.erase(queue_.begin(), until);
    if (low_ < 5 && own_low_ < 25) return;
    queue_.clear();
    rows_.clear();
    locked_ = false;
    ++locks_;
    last_end_ = std::max(last_end_, limit);
}

// A bit was lost, or it's another station now: it moves over, from the letter where the change was.
void NavtexLock::follow(int64_t letter) {
    if (++since_ < 12 || rows_.size() < 12) {
        challenge_ = 0;
        return;
    }
    const Row now = last(12);
    const auto best = static_cast<int>(std::max_element(now.begin(), now.end()) - now.begin());
    const auto own = static_cast<size_t>(way_), other = static_cast<size_t>(best);
    const bool near = best == beside_[0] || best == beside_[1];
    const bool better = now[other] >= (near ? 4.0f : 5.0f) && now[other] - now[own] >= (near ? 2.0f : 3.0f);
    challenge_ = best != way_ && better ? challenge_ + 1 : 0;
    if (challenge_ < 3) return;

    float sum = 0;
    for (const Row& r : rows_) sum += r[other];
    float most = sum;
    size_t from = 0;
    for (size_t i = 0; i < rows_.size(); ++i) {
        sum += rows_[i][own] - rows_[i][other];
        if (sum > most) most = sum, from = i + 1;
    }
    const auto n = static_cast<int64_t>(rows_.size());
    const int64_t cut = std::max(14 * (letter - n + 1 + static_cast<int64_t>(from)) + 35, base_);
    std::erase_if(queue_, [&](const Waiting& w) { return w.end > cut; });
    way_ = best;
    beside_ = beside(best);
    if (!near) pair_ = NavtexPair();
    align(best, cut);
    low_ = own_low_ = challenge_ = since_ = run_ = idle_ = 0;
    same_ = 0;
    idle_bits_.clear();
    read_on();
}
}  // namespace ox::digital
