// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/birdie.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#include "picture.hpp"

#include <algorithm>
#include <cmath>

namespace ox::scanner {
namespace {
constexpr double over_floor_db = 14;  // a thin peak is this much over the noise
constexpr double narrow_db = 8;       // and this much over what is 4 points away
constexpr size_t around = 4;

size_t middle(const Line& l) {
    return l.db.size() / 2;
}

// The points between two frequencies, as far as the picture has them.
std::span<const float> between(const Line& l, double from_hz, double to_hz) {
    const double step = step_of(l), first = l.centre_hz - l.span_hz / 2;
    const auto last = static_cast<double>(l.db.size()) - 1;
    const double from = std::max(std::ceil((from_hz - first) / step), 0.);
    const double to = std::min(std::floor((to_hz - first) / step), last);
    if (to < from) return {};
    return std::span(l.db).subspan(static_cast<size_t>(from), static_cast<size_t>(to - from) + 1);
}
}  // namespace

double step_of(const Line& l) {
    return l.span_hz / static_cast<double>(std::max<size_t>(l.db.size(), 2) - 1);
}

bool taken_at(const Line& l, double dial_hz) {
    return std::abs(l.centre_hz - dial_hz) <= step_of(l);
}

double hz_at(const Line& l, double point) {
    return l.centre_hz - l.span_hz / 2 + point * step_of(l);
}

bool can_say(const Line& l, size_t point) {
    const size_t off = point > middle(l) ? point - middle(l) : middle(l) - point;
    return point >= edge_points && point + edge_points < l.db.size() && off > middle_points;
}

double floor_of(std::vector<float> db) {
    if (db.empty()) return -200;
    const auto quarter = db.begin() + static_cast<std::ptrdiff_t>(db.size() / 4);
    std::nth_element(db.begin(), quarter, db.end());
    return *quarter;
}

std::optional<double> strongest(const Line& l, double from_hz, double to_hz, size_t ends) {
    if (from_hz < hz_at(l, static_cast<double>(ends)) ||
        to_hz > hz_at(l, static_cast<double>(l.db.size() - ends)))
        return {};
    std::optional<double> most;
    for (size_t i = ends; i + ends < l.db.size(); ++i) {
        const double hz = hz_at(l, static_cast<double>(i));
        const size_t off = i > middle(l) ? i - middle(l) : middle(l) - i;
        if (hz < from_hz || hz > to_hz || off <= middle_points) continue;
        most = std::max(most.value_or(-200), static_cast<double>(l.db[i]));
    }
    return most;
}

std::optional<double> floor_between(const Line& l, double from_hz, double to_hz) {
    const auto some = between(l, std::max(from_hz, hz_at(l, edge_points)),
                              std::min(to_hz, hz_at(l, static_cast<double>(l.db.size() - edge_points))));
    if (some.size() < 8) return {};
    return floor_of({some.begin(), some.end()});
}

double in_width(double dbm_a_point, double step_hz, double width_hz) {
    return dbm_a_point + 10 * std::log10(width_hz / step_hz);
}

std::vector<Peak> peaks(const Line& l) {
    std::vector<Peak> out;
    if (l.db.size() <= 2 * edge_points) return out;
    const double least = floor_of(l.db) + over_floor_db;
    for (size_t i = edge_points; i + edge_points < l.db.size(); ++i) {
        const double here = l.db[i], left = l.db[i - 1], right = l.db[i + 1];
        if (!can_say(l, i) || here < least || here < left || here < right) continue;
        if (here - std::max(l.db[i - around], l.db[i + around]) < narrow_db) continue;
        // Where the top is between the points, from how high those beside it are.
        const double bend = left - 2 * here + right;
        const double off = bend < 0 ? std::clamp((left - right) / (2 * bend), -0.5, 0.5) : 0;
        out.push_back({hz_at(l, static_cast<double>(i) + off), here});
    }
    return out;
}

void Mean::add(const Line& l) {
    if (lines_ &&
        (l.centre_hz != last_.centre_hz || l.span_hz != last_.span_hz || l.db.size() != watts_.size()))
        lines_ = 0;
    if (!lines_) watts_.assign(l.db.size(), 0);
    for (size_t i = 0; i < l.db.size(); ++i) watts_[i] += std::pow(10, l.db[i] / 10);
    last_ = l;
    ++lines_;
}

Line Mean::picture() const {
    Line l = last_;
    for (size_t i = 0; i < l.db.size(); ++i)
        l.db[i] = static_cast<float>(10 * std::log10(std::max(watts_[i] / lines_, 1e-20)));
    return l;
}
}  // namespace ox::scanner
