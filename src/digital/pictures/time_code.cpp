#include "time_code.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

#include "digital/reader.hpp"

namespace ox::digital {
namespace {
constexpr int turn_hz = 25, turn = rate / turn_hz;  // every multiple of 25 Hz comes round in so many samples
constexpr int code_hz = 100, cycle = rate / code_hz;
constexpr int box = rate / 100;
constexpr int64_t cycles = 6400;

constexpr float clear = 0.3f;     // nearer to one kind of pulse than to the next one by so much
constexpr float contrast = 1.5f;  // the high level over the low one, at least. The station sends about 3

// What each second has to be: '-' and 'P' themselves, 'b' a bit of the date or the time, 'x' anything.
constexpr const char* form = "-xxxbbbbxPbbbbxbbbxPbbbbxbbxxPbbbbxbbbbPbbxxxxxxxPxbxxxxxxxP";

constexpr std::array<int, 4> part_from{40, 215, 515, 815}, part_to{190, 490, 790, 980};  // ms

double cycle_at(double start, size_t second, int ms) {
    return (start + (static_cast<double>(second) + ms / 1000.0) * rate) / cycle;
}

// The middle one of the levels in the five seconds around it. Second 0 has no pulse.
float around(const MinuteLevels& levels, size_t second, size_t part) {
    const size_t first = std::clamp<size_t>(second, 3, 57) - 2;
    std::array<float, 5> v;
    for (size_t i = 0; i < v.size(); ++i) v[i] = levels[first + i][part];
    std::nth_element(v.begin(), v.begin() + 2, v.end());
    return v[2];
}

char pulse(const MinuteLevels& levels, size_t second) {
    const float high = around(levels, second, 0), low = around(levels, second, 3);
    if (!(high > contrast * low)) return '?';
    float best = std::numeric_limits<float>::infinity(), next = best;
    char is = '?';
    for (size_t lasts = 0; lasts < 4; ++lasts) {
        float off = 0;
        for (size_t part = 0; part < 4; ++part) {
            const float x = (levels[second][part] - low) / (high - low) - (part < lasts ? 1.0f : 0.0f);
            off += x * x;
        }
        if (off < best) {
            next = best;
            best = off;
            is = "-01P"[lasts];
        } else {
            next = std::min(next, off);
        }
    }
    return next - best < clear ? '?' : is;
}
}  // namespace

std::optional<std::time_t> read_code(const std::string& pulses) {
    if (pulses.size() != 60) return {};
    for (size_t s = 0; s < 60; ++s) {
        const bool bit = pulses[s] == '0' || pulses[s] == '1';
        if (form[s] == 'b' ? !bit : form[s] != 'x' && pulses[s] != form[s]) return {};
    }
    const auto digit = [&](size_t second, size_t bits) {  // the lowest bit first
        int v = 0;
        for (size_t i = 0; i < bits; ++i) v |= (pulses[second + i] == '1') << i;
        return v;
    };
    const int minute_1 = digit(10, 4), hour_1 = digit(20, 4), day_1 = digit(30, 4), day_10 = digit(35, 4);
    const int minute = digit(15, 3) * 10 + minute_1, hour = digit(25, 2) * 10 + hour_1;
    const int day = digit(40, 2) * 100 + day_10 * 10 + day_1;
    const int year_1 = digit(4, 4);
    int year = 2000 + digit(51, 1) * 10 + year_1;
    while (year < code_first_year) year += 20;
    for (size_t i = 1; i < 4; ++i) {  // 20, 40 and 80 are sent as well, under the voice
        const char bit = pulses[51 + i];
        if ((bit == '0' || bit == '1') && bit != '0' + (year / 10 % 10 >> i & 1)) return {};
    }
    if (std::max({minute_1, hour_1, day_1, day_10, year_1}) > 9 || minute > 59 || hour > 23) return {};
    if (day < 1 || day > (year % 4 ? 365 : 366)) return {};
    std::tm t{};
    t.tm_year = year - 1900;
    t.tm_mday = day;  // of the year, as a day of January
    t.tm_hour = hour;
    t.tm_min = minute;
    return timegm(&t);
}

std::optional<std::time_t> read_code(const MinuteLevels& levels) {
    std::string pulses;
    for (size_t s = 0; s < 60; ++s) pulses += pulse(levels, s);
    return read_code(pulses);
}

TimeCode::TimeCode(int carrier_hz)
    : carrier_(carrier_hz / turn_hz), box_(static_cast<size_t>(box)), cycles_(static_cast<size_t>(cycles)) {
    for (int i = 0; i < turn; ++i) turn_.emplace_back(std::polar(1.0, -2 * std::numbers::pi * i / turn));
}

void TimeCode::hear(std::span<const float> samples) {
    for (const float x : samples) hear(x);
}

void TimeCode::hear(float x) {
    const int64_t i = samples_++;
    const auto at = static_cast<size_t>(i % box);
    const std::complex<float> z = x * turn_[static_cast<size_t>(i * carrier_ % turn)];
    sum_ += std::complex<double>(z - box_[at]);
    box_[at] = z;
    if (i < box) return;

    // The sample in the middle of the box, on the phase of the box: what a detector for AM gives.
    const int64_t middle = i - box / 2, now = middle / cycle;
    const std::complex<float> on = box_[(at + static_cast<size_t>(box / 2)) % static_cast<size_t>(box)],
                              carrier(sum_);
    const float am = (on * std::conj(carrier)).real();
    Cycle& c = cycles_[static_cast<size_t>(now % cycles)];
    if (now != cycle_) {
        cycle_ = now;
        c = {};
    }
    c.tone += am * turn_[static_cast<size_t>(middle * (code_hz / turn_hz) % turn)];
    c.power += std::norm(carrier);
}

bool TimeCode::whole(double start) const {
    const double first = cycle_at(start, 0, 0), last = cycle_at(start, 59, part_to[3]);
    return first >= 0 && static_cast<double>(cycle_) >= last && static_cast<double>(cycle_) - first < cycles;
}

MinuteLevels TimeCode::levels(double start) const {
    MinuteLevels out{};
    for (size_t s = 0; s < 60; ++s)
        for (size_t part = 0; part < 4; ++part) {
            const auto from = static_cast<int64_t>(std::ceil(cycle_at(start, s, part_from[part])));
            const auto to = static_cast<int64_t>(cycle_at(start, s, part_to[part]));
            std::complex<float> tone;
            float power = 0;
            for (int64_t c = from; c < to; ++c) {
                tone += cycles_[static_cast<size_t>(c % cycles)].tone;
                power += cycles_[static_cast<size_t>(c % cycles)].power;
            }
            out[s][part] = power > 0 ? std::abs(tone) / power : 0;
        }
    return out;
}
}  // namespace ox::digital
