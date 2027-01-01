// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00, under the LGPL 2.1 or later: see plan.hpp.
//   src/wefax/plan.c: from OlivLoze's fork (F4OLI)
#include "plan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ox::online::weather {
namespace {
#include "plan.inc"

constexpr double day = 86400;
constexpr double early_s = 10;       // tuned so long before it begins
constexpr double late_s = 90;        // one that was missed by so much is taken all the same
constexpr double join_left_s = 120;  // one under way is only worth it with so much still to come
constexpr double end_s = 30;  // and it's over so long before its time is, in case its stop tone wasn't heard

double began(const Slot& slot, double utc) {
    return utc - since(slot, utc);
}
}  // namespace

std::span<const Slot> chart_plan() {
    return plan_slots;
}

std::span<const char* const> chart_kinds() {
    return plan_kinds;
}

double since(const Slot& slot, double utc) {
    return std::remainder(utc - slot.minute * 60.0, day);
}

const Slot* slot_of(int64_t hz, double utc) {
    const Slot* best = nullptr;
    for (const Slot& s : plan_slots) {
        const double ago = since(s, utc);
        if (std::abs(s.hz - hz) > 50 || ago < -60 || ago > 180) continue;
        if (!best || std::abs(ago) < std::abs(since(*best, utc))) best = &s;
    }
    return best;
}

Coming next_of(int kind, double utc) {
    Coming next{nullptr, 0};
    for (const Slot& s : plan_slots) {
        if (kind >= 0 && s.kind != kind) continue;
        const double ago = since(s, utc), time = utc - ago + (ago > 0 ? day : 0);
        if (!next.slot || time < next.time) next = {&s, time};
    }
    return next;
}

const Slot& Follow::now(double utc, std::optional<double> coming) {
    if (!current_) {
        for (const Slot& s : plan_slots) {
            const double ago = since(s, utc);
            if (ago >= 0 && ago < s.seconds - join_left_s && (!current_ || ago < since(*current_, utc)))
                current_ = &s;
        }
        joined_ = current_ != nullptr;
        if (!current_) current_ = next_of(-1, utc).slot;
        began_ = began(*current_, utc);
        return *current_;
    }
    // One of the plan that is coming in goes on to its end. Any other gives way.
    if (coming) {
        const Slot* its = slot_of(current_->hz, *coming);
        if (!its && *coming >= began_ && *coming < began_ + current_->seconds) its = current_;  // joined
        if (its && utc < began(*its, *coming) + its->seconds - end_s) return *current_;
    }
    const Slot* next = nullptr;
    for (const Slot& s : plan_slots) {
        const double ago = since(s, utc), time = utc - ago;
        if (time <= began_ || ago > late_s || ago < -early_s) continue;
        if (!next || time < began(*next, utc)) next = &s;
    }
    if (next) {
        current_ = next;
        began_ = began(*next, utc);
    }
    return *current_;
}
}  // namespace ox::online::weather
