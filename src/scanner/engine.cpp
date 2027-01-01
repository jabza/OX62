// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/scan.c, src/scan.h: Copyright (c) 2026 RF.Guru

#include "engine.hpp"

#include <algorithm>
#include <numeric>
#include <utility>

namespace ox::scanner {
namespace {
// Once stopped, it stays on air down to this much under the level: a voice isn't equally loud all the time.
constexpr double stays_db = 3;
// What a quiet frequency may rise on each visit, so that a band that gets noisier doesn't stop it everywhere.
constexpr double rises_db = 0.5;
constexpr size_t enough_known = 5;
constexpr Ms look_ms = 120;       // the least a look takes
constexpr Ms no_answer_ms = 750;  // and the most without a reading
}  // namespace

// ---- What is quiet

void Quiet::start(std::vector<std::string> groups) {
    groups_ = std::move(groups);
    dbm_.assign(groups_.size(), {});
}

// Somebody who was there from the start would be taken for the quiet of that frequency. So with enough others
// known, it's never more than the lower quarter of those.
std::optional<double> Quiet::at(size_t i) const {
    std::vector<double> known;
    for (size_t k = 0; k < dbm_.size(); ++k)
        if (dbm_[k] && groups_[k] == groups_[i]) known.push_back(*dbm_[k]);
    if (known.size() < enough_known) return dbm_[i];
    const auto quarter = known.begin() + static_cast<std::ptrdiff_t>(known.size() / 4);
    std::nth_element(known.begin(), quarter, known.end());
    return std::min(*quarter, dbm_[i].value_or(*quarter));
}

void Quiet::learn(size_t i, double dbm) {
    dbm_[i] = dbm_[i] ? std::min(dbm, *dbm_[i] + rises_db) : dbm;
}

// ---- Going round

void Engine::start_list(std::vector<std::string> groups) {
    state_ = State::stopped;
    once_ = tune_now_ = false;
    ignored_.assign(groups.size(), false);
    quiet_.start(std::move(groups));
    place_ = at_ = 0;
    round_ = 1;
    round_took_.reset();
}

void Engine::ignore(size_t i, bool on) {
    if (i < ignored_.size()) ignored_[i] = on;
}

bool Engine::all_ignored() const {
    return std::find(ignored_.begin(), ignored_.end(), false) == ignored_.end();
}

// The next place in the order from this one on, with one that isn't ignored.
std::optional<size_t> Engine::first_from(size_t place) const {
    for (size_t k = 0; k < order_.size(); ++k) {
        if (once_ && place + k >= order_.size()) return {};
        const size_t j = (place + k) % order_.size();
        if (!ignored_[order_[j]]) return j;
    }
    return {};
}

void Engine::start(size_t from, Ms now) {
    once_ = false;
    order_.resize(ignored_.size());
    std::iota(order_.begin(), order_.end(), 0);
    round_ = 1;
    round_began_ = last_reading_ = now;
    round_took_.reset();
    whole_round_ = true;
    if (const auto first = first_from(from))
        tune(*first, now);
    else
        state_ = State::stopped;
}

void Engine::look_at(std::vector<size_t> these, Ms now) {
    once_ = true;
    order_ = std::move(these);
    last_reading_ = now;
    if (const auto first = first_from(0))
        tune(*first, now);
    else
        state_ = State::stopped;
}

void Engine::tune(size_t place, Ms now) {
    state_ = State::looking;
    place_ = place;
    at_ = order_[place];
    tuned_ = now;
    sum_ = 0;
    readings_ = 0;
    tune_now_ = true;
}

void Engine::go_on(Ms now) {
    const auto to = first_from(place_ + 1);
    if (!to) {
        state_ = State::stopped;
        return;
    }
    if (*to <= place_) {
        ++round_;
        if (std::exchange(whole_round_, true)) round_took_ = now - round_began_;
        round_began_ = now;
    }
    tune(*to, now);
}

void Engine::carry_on(Ms now) {
    whole_round_ = false;
    last_reading_ = now;
    if (order_.empty()) return start(0, now);
    go_on(now);
}

void Engine::skip(Ms now) {
    if (state_ == State::stopped) return;
    if (state_ == State::on_air) round_began_ += now - stopped_at_;  // a round is the time it takes to look
    go_on(now);
}

std::optional<double> Engine::level(size_t i) const {
    if (fixed_ || i >= size()) return fixed_;
    const auto quiet = quiet_.at(i);
    return quiet ? std::optional(*quiet + over_quiet_db) : std::nullopt;
}

void Engine::reading(Ms now, double dbm) {
    last_reading_ = now;
    if (state_ == State::looking) {
        sum_ += dbm;
        ++readings_;
    } else if (state_ == State::on_air) {
        const auto least = level(at_);
        if (least && dbm >= *least - stays_db) last_on_air_ = now;
    }
}

void Engine::judge(Ms now) {
    const double dbm = sum_ / readings_;
    const auto least = level(at_);
    if (least && dbm >= *least) {
        state_ = State::on_air;
        stopped_at_ = last_on_air_ = now;
        return;
    }
    quiet_.learn(at_, dbm);
    go_on(now);
}

std::optional<size_t> Engine::next(Ms now) {
    if (!tune_now_ && state_ == State::looking) {
        if (readings_ && now - tuned_ >= look_ms)
            judge(now);
        else if (!readings_ && now - tuned_ >= no_answer_ms)
            go_on(now);
    } else if (!tune_now_ && state_ == State::on_air && now - last_on_air_ >= wait_) {
        skip(now);
    }
    if (!std::exchange(tune_now_, false) || state_ == State::stopped) return {};
    return at_;
}
}  // namespace ox::scanner
