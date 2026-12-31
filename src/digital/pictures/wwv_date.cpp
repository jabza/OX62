#include "wwv_date.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace ox::digital {
namespace {
constexpr int years = 20;
constexpr double clear = 4.5;  // widths of the noise. Asked 44,800 times with seconds in disorder: no date

using Bits = uint64_t;  // one for each second

Bits in_seconds(int value, std::initializer_list<int> seconds) {
    Bits out = 0;
    int i = 0;
    for (const int s : seconds) out |= static_cast<Bits>(value >> i++ & 1) << s;
    return out;
}

Bits clock_bits(int minute) {
    const int m = minute % 60, h = minute / 60;
    return in_seconds(m % 10, {10, 11, 12, 13}) | in_seconds(m / 10, {15, 16, 17}) |
           in_seconds(h % 10, {20, 21, 22, 23}) | in_seconds(h / 10, {25, 26});
}

Bits date_bits(int year, int day) {
    return in_seconds(year % 10, {4, 5, 6, 7}) | in_seconds(year / 10 % 10, {51}) |
           in_seconds(day % 10, {30, 31, 32, 33}) | in_seconds(day / 10 % 10, {35, 36, 37, 38}) |
           in_seconds(day / 100, {40, 41});
}

// The seconds that carry them. The voice covers the bits for 20, 40 and 80 years.
const Bits clock_seconds = in_seconds(15, {10, 11, 12, 13}) | in_seconds(7, {15, 16, 17}) |
                           in_seconds(15, {20, 21, 22, 23}) | in_seconds(3, {25, 26});
const Bits date_seconds = in_seconds(15, {4, 5, 6, 7}) | in_seconds(1, {51}) |
                          in_seconds(15, {30, 31, 32, 33}) | in_seconds(15, {35, 36, 37, 38}) |
                          in_seconds(3, {40, 41});

double fits(Bits code, Bits seconds, const std::array<float, 60>& heard) {
    double out = 0;
    for (; seconds; seconds &= seconds - 1) {
        const int s = std::countr_zero(seconds);
        out += code >> s & 1 ? heard[static_cast<size_t>(s)] : -heard[static_cast<size_t>(s)];
    }
    return out;
}

int days_in(int year) {
    return year % 4 ? 365 : 366;  // right until 2099
}

struct Day {
    int year, day;
    Day next() const { return day < days_in(year) ? Day{year, day + 1} : Day{year + 1, 1}; }
    Bits bits() const { return date_bits(year, day); }
};

const std::vector<Day>& all_days() {
    static const std::vector<Day> days = [] {
        std::vector<Day> out;
        for (Day d{code_first_year, 1}; d.year < code_first_year + years; d = d.next()) out.push_back(d);
        return out;
    }();
    return days;
}

// The one that fits best, when every other lies clearly behind it. differ says in how many of the seconds
// that were heard two of them aren't the same.
template <class Fits, class Differ>
std::optional<int> best_of(int count, double noise, Fits how_well, Differ differ) {
    std::vector<double> all;
    for (int i = 0; i < count; ++i) all.push_back(how_well(i));
    const auto top = std::max_element(all.begin(), all.end());
    const int best = static_cast<int>(top - all.begin());
    for (int i = 0; i < count; ++i) {
        if (i == best) continue;
        const double ahead = *top - all[static_cast<size_t>(i)];
        if (ahead <= clear * 2 * noise * std::sqrt(static_cast<double>(differ(best, i)))) return {};
    }
    return best;
}
}  // namespace

void WwvDate::add(int minute, const MinuteLevels& levels) {
    Minute m{minute, {}, {}};
    for (size_t s = 0; s < 60; ++s) {
        // High and low from the five seconds around it, so fading doesn't count.
        const size_t first = std::clamp<size_t>(s, 3, 57) - 2;
        std::array<float, 5> high, low;
        for (size_t i = 0; i < 5; ++i) high[i] = levels[first + i][0], low[i] = levels[first + i][3];
        std::nth_element(high.begin(), high.begin() + 2, high.end());
        std::nth_element(low.begin(), low.begin() + 2, low.end());
        const float span = std::max(high[2] - low[2], 0.3f * high[2]);
        const auto sure = [&](size_t part) {
            return span > 0 ? std::clamp((levels[s][part] - low[2]) / span - 0.5f, -1.0f, 1.0f) : 0.0f;
        };
        m.one[s] = sure(1);
        m.marker[s] = sure(2);
    }
    all_.push_back(m);
}

// From the seconds whose pulse is known: the markers, and those that are always 0. Nothing: there is no code.
std::optional<double> WwvDate::noise() const {
    double sum = 0, squares = 0;
    int n = 0;
    for (const Minute& m : all_)
        for (const size_t s : {9, 19, 29, 39, 49, 59, 8, 14, 18, 24, 27, 28, 34, 42, 43, 44})
            for (const float x : {m.one[s], m.marker[s]}) {
                const double right = s % 10 == 9 ? x : -x;
                sum += right;
                squares += right * right;
                ++n;
            }
    const double mean = sum / n;
    const double out = std::sqrt(std::max(0.0, squares / n - mean * mean)) + 0.02;
    if (mean < 0.15 || mean * std::sqrt(static_cast<double>(n)) < clear * out) return {};
    return out;
}

std::optional<std::time_t> WwvDate::look() const {
    if (all_.size() < 2) return {};
    const auto noise = this->noise();
    if (!noise) return {};
    const auto clock_of = [](int first, const Minute& m) { return clock_bits((first + m.n + 1440) % 1440); };
    const auto clock = best_of(
        1440, *noise,
        [&](int first) {
            double out = 0;
            for (const Minute& m : all_) out += fits(clock_of(first, m), clock_seconds, m.one);
            return out;
        },
        [&](int a, int b) {
            int n = 0;
            for (const Minute& m : all_)
                n += std::popcount((clock_of(a, m) ^ clock_of(b, m)) & clock_seconds);
            return n;
        });
    if (!clock) return {};

    // What was heard before midnight and after it.
    std::array<std::array<float, 60>, 2> sum{};
    std::array<int, 2> used{};
    for (const Minute& m : all_) {
        const size_t next = *clock + m.n >= 1440;
        ++used[next];
        for (size_t s = 0; s < 60; ++s) sum[next][s] += m.one[s];
    }
    const std::vector<Day>& days = all_days();
    const auto day_at = [&](int i) { return days[static_cast<size_t>(i)]; };
    const auto day = best_of(
        static_cast<int>(days.size()), *noise,
        [&](int i) {
            return fits(day_at(i).bits(), date_seconds, sum[0]) +
                   (used[1] ? fits(day_at(i).next().bits(), date_seconds, sum[1]) : 0);
        },
        [&](int a, int b) {
            return used[0] * std::popcount((day_at(a).bits() ^ day_at(b).bits()) & date_seconds) +
                   used[1] *
                       std::popcount((day_at(a).next().bits() ^ day_at(b).next().bits()) & date_seconds);
        });
    if (!day) return {};
    std::tm t{};
    t.tm_year = day_at(*day).year - 1900;
    t.tm_mday = day_at(*day).day;
    t.tm_min = *clock;
    return timegm(&t);
}
}  // namespace ox::digital
