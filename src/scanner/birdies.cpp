// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/birdie.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#include "birdies.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "common/bands.hpp"

namespace ox::scanner {
namespace {
constexpr Ms settle_ms = 400;  // after a step, before the first picture that counts
constexpr Ms give_up_ms = 1500;
constexpr double aside_points = 16;  // how far the dial moves for the second look
constexpr size_t steps_to_know = 8;  // before it says how long the rest takes

// ITU Radio Regulations, article 5, and its appendices 17 (ships) and 26 and 27 (aircraft).
struct Khz {
    int from, to;
};
constexpr std::array aircraft{Khz{2850, 3155},   Khz{3400, 3500},   Khz{4650, 4750},   Khz{5450, 5730},
                              Khz{6525, 6765},   Khz{8815, 9040},   Khz{10005, 10100}, Khz{11175, 11400},
                              Khz{13200, 13360}, Khz{15010, 15100}, Khz{17900, 18030}, Khz{21924, 22000},
                              Khz{23200, 23350}};
constexpr std::array ships{Khz{415, 525},     Khz{2170, 2195},   Khz{4063, 4438},   Khz{6200, 6525},
                           Khz{8195, 8815},   Khz{12230, 13200}, Khz{16360, 17410}, Khz{18780, 18900},
                           Khz{19680, 19800}, Khz{22000, 22855}, Khz{25070, 25210}, Khz{26100, 26175}};
constexpr Khz citizens{26560, 27996};
}  // namespace

std::vector<Stretch> used_stretches(int region) {
    std::vector<Stretch> all;
    for (const Band& b : bands(region)) all.push_back({band_title(b.from_hz, region), b.from_hz, b.to_hz});
    const auto add = [&](const char* name, Khz k) {
        all.push_back({name, int64_t{k.from} * 1000, int64_t{k.to} * 1000});
    };
    for (const Khz k : aircraft) add("aircraft", k);
    for (const Khz k : ships) add("ships", k);
    add("CB", citizens);
    std::stable_sort(all.begin(), all.end(),
                     [](const Stretch& a, const Stretch& b) { return a.from_hz < b.from_hz; });
    // Where two share a bit, it's looked at once.
    std::vector<Stretch> out;
    for (Stretch s : all) {
        if (!out.empty()) s.from_hz = std::max(s.from_hz, out.back().to_hz);
        if (s.from_hz < s.to_hz) out.push_back(s);
    }
    return out;
}

std::vector<Birdie> in_both(const Line& a, const Line& b) {
    const auto pa = peaks(a), pb = peaks(b);
    const double near = std::max(step_of(a), step_of(b));
    const auto has = [&](const std::vector<Peak>& all, double hz) {
        return std::any_of(all.begin(), all.end(),
                           [&](const Peak& p) { return std::abs(p.hz - hz) <= near; });
    };
    // Whether a picture could have shown it, but for its middle.
    const auto hidden = [](const Line& l, double hz) {
        return std::abs(hz - l.centre_hz) <= (middle_points + 1) * step_of(l);
    };
    std::vector<Birdie> out;
    for (const Peak& p : pa)
        if (has(pb, p.hz) || hidden(b, p.hz)) out.push_back({std::llround(p.hz), p.dbm});
    for (const Peak& p : pb)
        if (hidden(a, p.hz)) out.push_back({std::llround(p.hz), p.dbm});
    return out;
}

BirdieSearch::BirdieSearch(std::vector<Stretch> where, double span_hz, Ms now)
    : where_(std::move(where)), span_hz_(span_hz), began_(now), tuned_(now) {
    const double point = span_hz / 511;  // a picture has 512
    const double seen = span_hz - 2 * point * static_cast<double>(edge_points);
    for (size_t i = 0; i < where_.size(); ++i) {
        const auto from = static_cast<double>(where_[i].from_hz), to = static_cast<double>(where_[i].to_hz);
        for (double left = from; left < to; left += span_hz * 3 / 4) {
            // The last one ends where the stretch does: the radio may not tune any further.
            const double hz = std::max(std::min(left, to - seen), from) + seen / 2;
            steps_.push_back({i, std::llround(hz)});
            if (left + seen >= to) break;
        }
    }
}

int64_t BirdieSearch::hz() const {
    const int64_t hz = done() ? 0 : steps_[at_].hz;
    return second_ ? hz - std::llround(aside_points * span_hz_ / 511) : hz;
}

const std::string& BirdieSearch::where() const {
    return where_[steps_[std::min(at_, steps_.size() - 1)].stretch].name;
}

int BirdieSearch::percent() const {
    return static_cast<int>(at_ * 100 / std::max<size_t>(steps_.size(), 1));
}

std::optional<int> BirdieSearch::left_s(Ms now) const {
    if (at_ < steps_to_know) return {};
    const double each = static_cast<double>(now - began_) / static_cast<double>(at_);
    return static_cast<int>(std::ceil(each * static_cast<double>(steps_.size() - at_) / 1000));
}

bool BirdieSearch::line(Ms now, const Line& l) {
    if (done()) return false;
    const bool from_here = taken_at(l, static_cast<double>(hz()));
    if (!from_here || l.sending || now - tuned_ < settle_ms) return tick(now);
    if (!second_) {
        first_ = l;
        second_ = true;
        tuned_ = now;
        return true;
    }
    std::vector<Birdie> some = in_both(first_, l);
    const Stretch& s = where_[steps_[at_].stretch];
    std::erase_if(some, [&](const Birdie& b) { return b.hz < s.from_hz || b.hz > s.to_hz; });
    add(some);
    next(now);
    return true;
}

bool BirdieSearch::tick(Ms now) {
    if (done() || now - tuned_ < give_up_ms) return false;
    next(now);
    return true;
}

void BirdieSearch::next(Ms now) {
    second_ = false;
    tuned_ = now;
    ++at_;
}

// Two pictures overlap, so one birdie can be in both of them.
void BirdieSearch::add(const std::vector<Birdie>& some) {
    for (const Birdie& b : some) {
        const auto same = std::find_if(found_.begin(), found_.end(), [&](const Birdie& f) {
            return std::abs(static_cast<double>(f.hz - b.hz)) <= span_hz_ / 511;
        });
        if (same == found_.end())
            found_.push_back(b);
        else if (b.dbm > same->dbm)
            *same = b;
    }
}
}  // namespace ox::scanner
