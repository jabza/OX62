#include "minute_mark.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

#include "digital/reader.hpp"

namespace ox::digital {
namespace {
using Dot = std::complex<float>;

// How far each has to stand out, in widths of the noise. Measured with noise, Morse, speech and carriers for
// 77 hours: none of them was taken for a minute.
constexpr double second_out = 5, minute_out = 6, next_best_out = 3;
constexpr float loudest = 20;  // so much of one second counts, against a crash

// The middle of them and how far they spread. A few large ones don't move either.
std::pair<double, double> middle_and_spread(std::vector<double> v) {
    const auto m = v.begin() + std::ssize(v) / 2;
    std::nth_element(v.begin(), m, v.end());
    const double middle = *m;
    for (double& x : v) x = std::abs(x - middle);
    std::nth_element(v.begin(), m, v.end());
    return {middle, std::max(1e-9, *m * 1.4826)};
}

Dot sum_of(const Dot* from, int n) {
    Dot out;
    for (int i = 0; i < n; ++i) out += from[i];
    return out;
}

int highest(const std::vector<double>& v) {
    return static_cast<int>(std::max_element(v.begin(), v.end()) - v.begin());
}
}  // namespace

MinuteMark::MinuteMark(const Pulses& pulses)
    : pulses_(pulses), step_(std::polar(1.0, -2 * std::numbers::pi * pulses.hz / rate)) {}

void MinuteMark::hear(std::span<const float> samples) {
    for (const float x : samples) {
        sum_ += turn_ * static_cast<double>(x);
        turn_ *= step_;
        if (++in_sum_ < rate / kept) continue;
        steps_.emplace_back(sum_ / static_cast<double>(in_sum_));
        sum_ = 0;
        in_sum_ = 0;
        turn_ /= std::abs(turn_);
    }
}

constexpr int noise_every = 3 * 500;  // steps: so slow fading and the receiver's volume control don't count

std::vector<float> MinuteMark::noise() const {
    constexpr int piece = kept / 50;
    std::vector<float> out, powers;
    for (int from = 0; from + noise_every <= length(); from += noise_every) {
        powers.clear();
        for (int i = from; i + piece <= from + noise_every; i += piece)
            powers.push_back(std::norm(sum_of(&steps_[static_cast<size_t>(i)], piece)) / piece);
        const auto quiet = powers.begin() + std::ssize(powers) * 2 / 5;
        std::nth_element(powers.begin(), quiet, powers.end());
        out.push_back(std::max(1e-20f, *quiet / 0.51f));
    }
    out.push_back(out.back());
    return out;
}

// The second's pulse is twice as long as the nine that follow it. What it has more than those counts: a
// strong station fills half of each second, and by themselves they all look alike.
void MinuteMark::only_above_the_others(std::vector<double>& second) {
    constexpr size_t pulses = 10;
    const size_t apart = second.size() / pulses;
    for (size_t t = 0; t < apart; ++t) {
        std::array<double, pulses> all, sorted;
        for (size_t k = 0; k < pulses; ++k) all[k] = second[t + k * apart];
        sorted = all;
        std::nth_element(sorted.begin(), sorted.begin() + pulses / 2, sorted.end());
        const double usual = sorted[pulses / 2], most = std::max<double>(loudest, 5 * usual);
        for (size_t k = 0; k < pulses; ++k) second[t + k * apart] = std::min(all[k], most) - usual;
    }
}

MinuteMark::Answer MinuteMark::look() const {
    if (length() < 62 * kept) return {};
    const std::vector<float> quiet = noise();
    const auto noise_at = [&](int i) {
        return quiet[std::min(static_cast<size_t>(i / noise_every), quiet.size() - 1)];
    };
    // Of n steps added in phase, over the noise: 1 on average in noise. A crash counts no more than the most.
    const auto power = [&](int i, int n, float most) {
        const float p = std::norm(sum_of(&steps_[static_cast<size_t>(i)], n));
        return static_cast<double>(std::min(most, p / static_cast<float>(n) / noise_at(i)));
    };

    // The second: every one laid on the others.
    constexpr int fine = 2;
    const int tick = std::max(fine, steps(pulses_.short_s)), piece = std::min(tick, kept / 25);
    const float limit = pulses_.between ? 1e9f : loudest;
    std::vector<double> in_second(kept / fine), one(kept / fine);
    for (int s = 0; (s + 2) * kept <= length(); ++s) {
        for (int t = 0; t < kept / fine; ++t) {
            double sum = 0;
            int n = 0;
            for (int o = 0; o + piece <= tick; o += piece, ++n)
                sum += power(s * kept + t * fine + o, piece, limit);
            one[static_cast<size_t>(t)] = sum / n;
        }
        if (pulses_.between) only_above_the_others(one);
        for (size_t t = 0; t < one.size(); ++t) in_second[t] += one[t];
    }
    const auto [usual, spread] = middle_and_spread(in_second);
    const int second = highest(in_second) * fine;
    if ((in_second[static_cast<size_t>(second / fine)] - usual) / spread < second_out) return {};

    // The minute: the part of a second that only the long pulse fills. The quiet after it counts against it.
    constexpr int bit = kept / 25;
    const int from = tick + kept / 50, to = steps(pulses_.long_s) - kept / 50;
    const int after = steps(pulses_.long_s) + bit,
              after_to = std::min(kept - kept / 50, after - bit + kept / 5);
    const auto fills = [&](int at) {
        double half[2] = {0, 0}, rest = 0;
        int n[2] = {0, 0}, n_rest = 0;
        for (int o = from; o + bit <= to; o += bit) {
            const int which = o >= (from + to) / 2;
            half[which] += power(at + o, bit, 12);
            ++n[which];
        }
        for (int o = after; o + bit <= after_to; o += bit, ++n_rest) rest += power(at + o, bit, 12);
        const double a = half[0] / std::max(1, n[0]), b = half[1] / std::max(1, n[1]);
        return std::min((a + b) / 2, 2.5 * std::min(a, b)) -
               (n_rest ? std::max(0.0, rest / n_rest - 1.5) : 0);
    };
    std::vector<double> filled;
    for (int at = second; at + kept <= length(); at += kept) filled.push_back(fills(at));
    if (filled.size() < 61) return {};
    const auto [mean, wide] = middle_and_spread(filled);
    std::vector<double> in_minute(60);
    std::vector<int> count(60);
    for (size_t s = 0; s < filled.size(); ++s) in_minute[s % 60] += filled[s], ++count[s % 60];
    for (size_t s = 0; s < 60; ++s)
        in_minute[s] = (in_minute[s] / count[s] - mean) * std::sqrt(count[s]) / wide;
    const int minute = highest(in_minute);
    const double stands = in_minute[static_cast<size_t>(minute)];
    in_minute[static_cast<size_t>(minute)] = -1e9;
    int marks = 0;  // that were heard each by itself
    for (size_t s = static_cast<size_t>(minute); s < filled.size(); s += 60)
        marks += filled[s] > mean + 2 * wide;
    if (marks < 2 || stands < minute_out ||
        stands - *std::max_element(in_minute.begin(), in_minute.end()) < next_best_out)
        return {};

    // Its edge to 2 ms, over every second, as the short pulses begin where the long one does: the power after
    // it less the power before it.
    const int side = std::min(tick, kept / 20);
    // The second of a strong station was found up to 40 ms early: there too a part of its pulse is enough.
    constexpr int earlier = -15, later = 25;
    // And it has to stay under the limit, or its edge can't be seen.
    double usual_there = 10;
    for (int o = earlier; o <= later; ++o) {
        std::vector<double> there;
        for (int i = second + o; i + side < length(); i += kept)
            if (i >= 0) there.push_back(power(i, side, 1e9f));
        usual_there = std::max(usual_there, middle_and_spread(there).first);
    }
    const auto top = static_cast<float>(3 * usual_there);
    double most = -1e30;
    int edge = 0;
    for (int o = earlier; o <= later; ++o) {
        double sum = 0;
        for (int i = second + o; i + side < length(); i += kept)
            if (i >= side) sum += power(i, side, top) - power(i - side, side, top);
        if (sum > most) most = sum, edge = o;
    }
    return {true, static_cast<double>(minute * kept + second + edge) / kept};
}
}  // namespace ox::digital
