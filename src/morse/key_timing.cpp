// SPDX-License-Identifier: GPL-3.0-only
// This is from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later. Section 3 of
// that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January 2027: only for
// one's own key, and by the time of each edge in place of steps of 8 ms.
//   src/cw_decoder/element_timer.cpp, after Georgy Dyuldin's receiver in x6100_gui

#include "key_timing.hpp"

#include <algorithm>
#include <cmath>

namespace ox::morse {
namespace {
constexpr double slot_ms = 4;
constexpr double shortest_dot = 1200 / KeyTiming::fastest_wpm, longest_dot = 1200 / KeyTiming::slowest_wpm;
// In dots: a dash from 2, the next letter from 1.7 (a bit early, so that two don't run together), the next
// word from 5.
constexpr double dash_dots = 2, letter_dots = 1.7, word_dots = 5;
// With nothing after it a word ends later.
constexpr double silence_dots = 8.5, shortest_silence_ms = 200;
// A dot and a rest of the same length still meet when they come out a bit apart.
constexpr int spread = 4;
constexpr double fades = 0.9;
constexpr double least_peak = 0.08, least_new_peak = 0.25;  // of the highest: less is the edge of another
constexpr double next_group = 1.7;  // times the first one: dashes, or rests between letters
constexpr double group_ends = 2.2;  // times the first one, when there is no next
// More than this apart is another speed, once it was seen so often in a row and the lengths are enough to
// judge.
constexpr double other_speed = 0.25;
constexpr int sure_after = 3, enough_lengths = 8;
constexpr double follows = 0.3;
// Somebody leaning on the key, or tuning up.
constexpr double not_keying_dots = 8, not_keying_ms = 1200;
// Letters at speed with long rests between them, as beginners send: then words are further apart too.
constexpr int enough_rests = 8;
constexpr double stretched = 5.0 / 3, longest_word_rest_ms = 3000;
}  // namespace

void KeyTiming::set_borders() {
    dash_from_ = dash_dots * dot_ms_;
    letter_from_ = letter_dots * dot_ms_;
    word_from_ = word_dots * dot_ms_;
    const int n = std::min<int>(rests_seen_, rests_.size());
    if (n < enough_rests) return;
    auto rests = rests_;
    std::nth_element(rests.begin(), rests.begin() + n / 2, rests.begin() + n);
    const double usual = rests[static_cast<size_t>(n / 2)];
    word_from_ = std::max(word_from_, std::min(stretched * (usual - dot_ms_), longest_word_rest_ms));
}

void KeyTiming::start_over(double dot_ms) {
    lengths_.fill(0);
    seen_ = rests_seen_ = new_seen_ = 0;
    dot_ms_ = dot_ms;
    heard_speed_ = false;
    set_borders();
}

void KeyTiming::expect(double wpm) {
    const double ms = std::clamp(1200 / wpm, shortest_dot, longest_dot);
    if (std::fabs(ms - dot_ms_) > other_speed * dot_ms_) start_over(ms);
}

void KeyTiming::forget_key() {
    down_ = in_letter_ = in_word_ = false;
}

void KeyTiming::learn(double ms) {
    for (double& l : lengths_) l *= fades;
    const auto middle = static_cast<int>(std::lround(ms / slot_ms));
    if (middle < slots) {
        ++seen_;
        for (int k = -spread; k <= spread; ++k)
            if (middle + k >= 0 && middle + k < slots)
                lengths_[static_cast<size_t>(middle + k)] += spread + 1 - std::abs(k);
    }
    if (const double dot = dot_seen(least_peak); dot > 0) set_dot(std::clamp(dot, shortest_dot, longest_dot));
}

// The middle of the shortest group: dots come out a little long and the rests inside a letter as much short,
// so the top alone could be at either side.
double KeyTiming::dot_seen(double least) const {
    const double lowest = least * *std::max_element(lengths_.begin(), lengths_.end());
    const auto at = [&](int i) { return i < 0 || i >= slots ? 0 : lengths_[static_cast<size_t>(i)]; };
    const auto is_peak = [&](int i) { return at(i) >= lowest && at(i) > at(i - 1) && at(i) >= at(i + 1); };
    int first = 0;
    while (first < slots && !is_peak(first)) ++first;
    if (first == slots) return 0;
    int next = first + 1;
    while (next < slots && !(is_peak(next) && next >= next_group * first)) ++next;
    if (next == slots)
        next = std::clamp(static_cast<int>(std::lround(group_ends * first)), first + 1, slots - 1);
    const auto ends = std::min_element(lengths_.begin() + first, lengths_.begin() + next + 1);
    double all = 0, sum = 0;
    for (auto i = lengths_.begin(); i <= ends; ++i) {
        all += *i;
        sum += *i * static_cast<double>(i - lengths_.begin());
    }
    return all > 0 ? sum / all * slot_ms : 0;
}

void KeyTiming::set_dot(double ms) {
    if (std::fabs(ms - dot_ms_) <= other_speed * dot_ms_) {
        dot_ms_ += follows * (ms - dot_ms_);
        new_seen_ = 0;
        heard_speed_ |= seen_ >= enough_lengths;
        return set_borders();
    }
    // A few marks that broke up make a small peak far down, and the speed mustn't jump there.
    const double strict = std::clamp(dot_seen(least_new_peak), shortest_dot, longest_dot);
    if (seen_ < enough_lengths || std::fabs(strict - ms) > other_speed * ms) {
        new_seen_ = 0;
        return;
    }
    const bool again = new_seen_ > 0 && std::fabs(ms - new_dot_) <= other_speed * new_dot_;
    new_dot_ = ms;
    new_seen_ = again ? new_seen_ + 1 : 1;
    if (new_seen_ < sure_after) return;
    start_over(ms);
    heard_speed_ = true;
}

void KeyTiming::mark_ends(double ms, std::vector<Sign>& signs) {
    if (ms > std::max(not_keying_dots * dot_ms_, not_keying_ms)) return;
    signs.push_back(ms < dash_from_ ? Sign::dot : Sign::dash);
    in_letter_ = in_word_ = true;
    learn(ms);
}

void KeyTiming::rest_ends(double ms, std::vector<Sign>& signs) {
    time_is(since_ms_ + ms, signs);
    if (!in_word_) return;  // the first after a long time: nobody rested
    if (ms >= word_from_) signs.push_back(Sign::word_ends);
    if (ms >= letter_from_) {
        rests_[static_cast<size_t>(rests_seen_++) % rests_.size()] = ms;
        if (rests_seen_ == 2 * static_cast<int>(rests_.size())) rests_seen_ = rests_.size();
    }
    learn(ms);
}

void KeyTiming::edge(bool down, double at_ms, std::vector<Sign>& signs) {
    if (down == down_) return;
    const double ms = at_ms - since_ms_;
    if (down)
        rest_ends(ms, signs);
    else
        mark_ends(ms, signs);
    down_ = down;
    since_ms_ = at_ms;
}

void KeyTiming::time_is(double now_ms, std::vector<Sign>& signs) {
    if (down_) return;
    const double ms = now_ms - since_ms_;
    if (in_letter_ && ms >= letter_from_) {
        in_letter_ = false;
        signs.push_back(Sign::letter_ends);
    }
    // Whoever looks for the next letter isn't at the end of the word yet.
    if (in_word_ && ms >= std::max({word_from_, silence_dots * dot_ms_, shortest_silence_ms})) {
        in_word_ = false;
        signs.push_back(Sign::word_ends);
    }
}
}  // namespace ox::morse
