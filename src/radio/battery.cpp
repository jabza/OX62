// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/bat_watch.c: names no author
//   src/bat_est.c: Copyright (c) 2026 Giovanni Ricciardi IU1WXY

#include "battery.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace ox::radio {
using namespace std::chrono_literals;

namespace {
constexpr double empty_at = 7.0, not_empty_at = 7.2;
constexpr double nothing_measured = 3.0;
constexpr double strong_supply = 12.0;  // under it the battery runs down although it's plugged in
constexpr int too_warm_at = 45, cool_again_at = 42;  // what lithium cells may have while they charge

int percent_of(double volts) {
    // At 6.8 V and each 0.1 V above, on battery and receiving.
    constexpr std::array<int, 16> percent{0, 1, 1, 3, 9, 24, 42, 56, 65, 73, 80, 84, 88, 94, 98, 100};
    const auto i = std::lround((volts - 6.8) * 10);
    return percent[static_cast<size_t>(std::clamp(i, 0L, 15L))];
}

// Minutes a new battery takes from this percentage to empty, receiving. It isn't even: 10 to 20 goes fastest.
double minutes_of(int percent) {
    constexpr std::array<int, 10> each_ten{26, 18, 22, 26, 31, 27, 27, 28, 29, 22};
    double m = 0;
    for (int i = 0; i < 10; ++i)
        m += each_ten[static_cast<size_t>(i)] * std::clamp((percent - i * 10) / 10.0, 0.0, 1.0);
    return m;
}
}  // namespace

void Battery::reading(const chip::Packet& p, bool charging_allowed, Time now) {
    if (p.sending) sending_until_ = now + 30s;
    if (looked_ && now - *looked_ < 400ms) return;
    looked_ = now;
    if (!first_ && (p.battery_volts >= nothing_measured || p.supply_volts >= nothing_measured)) first_ = now;

    state_.steady = first_ && now - *first_ >= 15s;
    state_.there = !p.no_battery && p.battery_volts >= nothing_measured;
    state_.volts = p.battery_volts;
    follow_supply(p, now);
    follow_heat(p);
    // The chip's own flag for charging is on whenever it's plugged in.
    state_.charging = state_.plugged_in && charging_allowed && state_.there && !state_.too_warm;
    follow_empty(p);
    if (!state_.there) {
        state_.percent.reset();
        state_.minutes_left.reset();
        return;
    }
    if (!p.sending && (now >= sending_until_ || !state_.percent)) state_.percent = percent_from(p, now);
    state_.minutes_left =
        state_.steady && !state_.plugged_in && state_.percent ? minutes(*state_.percent, now) : std::nullopt;
}

void Battery::follow_supply(const chip::Packet& p, Time now) {
    const bool plugged = p.external_power || p.supply_volts >= 9;
    if (plugged != state_.plugged_in) {
        state_.plugged_in = plugged;
        supply_since_ = now;
        calm_volts_ = 0;
        began_.reset();
    }
    // At once when it's pulled out, but a plug that is only just in may still move.
    on_battery_ = !plugged || now - supply_since_ < 5s;

    if (p.supply_volts < strong_supply) {
        // Sending pulls it down for a moment, which says nothing about the charger.
        if (!p.sending || p.supply_volts < nothing_measured) {
            strong_since_.reset();
            strong_ = false;
        }
        return;
    }
    if (!strong_since_) strong_since_ = now;
    strong_ = strong_ || now - *strong_since_ >= 5s;
}

void Battery::follow_empty(const chip::Packet& p) {
    if (!state_.there || strong_ || p.battery_volts >= not_empty_at) {
        low_ = 0;
        empty_ = false;
        return;
    }
    low_ = state_.steady && p.battery_volts <= empty_at ? low_ + 1 : 0;
    if (low_ >= 3) empty_ = true;
}

// The chip says when it's too hot. What to do about it is ours.
void Battery::follow_heat(const chip::Packet& p) {
    if (p.battery_too_hot || p.battery_celsius >= too_warm_at)
        state_.too_warm = true;
    else if (p.battery_celsius <= cool_again_at)
        state_.too_warm = false;
}

int Battery::percent_from(const chip::Packet& p, Time now) {
    const int counted = std::clamp(p.battery_percent, 0, 100);
    // A reading goes back and forth between two steps, so it only goes up after a minute.
    if (p.battery_volts <= calm_volts_)
        above_since_.reset();
    else if (!above_since_)
        above_since_ = now;
    if (calm_volts_ == 0 || p.battery_volts < calm_volts_ || p.battery_volts > calm_volts_ + 0.15 ||
        (above_since_ && now - *above_since_ >= 60s)) {
        calm_volts_ = p.battery_volts;
        above_since_.reset();
    }
    const int measured = percent_of(calm_volts_);
    if (state_.plugged_in) {
        // While it charges the voltage says little, except near the top.
        const bool lost_count = calm_volts_ >= 8.2 && measured - counted > 25;
        return lost_count ? measured : std::max(counted, by_volts_ && state_.percent ? *state_.percent : 0);
    }
    // After charging with the radio off, the chip can say 0 to 3 % with a full battery.
    if (measured - counted > 25 || (counted == 0 && measured >= 9)) by_volts_ = true;
    if (std::abs(measured - counted) <= 10 && measured >= 25) by_volts_ = false;
    int percent = by_volts_ ? measured : counted;
    // An old battery ends sooner than the chip thinks.
    if (calm_volts_ <= 7.1)
        percent = std::min(percent, 3);
    else if (calm_volts_ <= 7.2)
        percent = std::min(percent, 10);
    return percent;
}

std::optional<int> Battery::minutes(int percent, Time now) {
    if (!began_ || percent > began_percent_) {
        began_ = now;
        began_percent_ = percent;
    }
    // Once it has gone down enough to say, how fast this one really goes.
    const double used = minutes_of(began_percent_) - minutes_of(percent);
    const double took = std::chrono::duration<double, std::ratio<60>>(now - *began_).count();
    const double pace = began_percent_ - percent >= 8 && used > 0 ? std::clamp(took / used, 0.25, 2.0) : 1;
    // To the nearest 5, as it isn't known any better.
    return static_cast<int>(std::lround(minutes_of(percent) * pace / 5)) * 5;
}
}  // namespace ox::radio
