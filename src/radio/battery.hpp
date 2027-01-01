// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/bat_watch.c: names no author
//   src/bat_est.c: Copyright (c) 2026 Giovanni Ricciardi IU1WXY

#pragma once
// The battery and the charger, from what the chip's packets say: how full it is, how long it lasts, and when
// the radio has to switch off before the chip cuts the power without a word.
//
// The numbers and the traps are from OpenX6X00's src/bat_watch.c and src/bat_est.c.
#include <chrono>
#include <optional>

#include "chip/stream.hpp"

namespace ox::radio {
class Battery {
public:
    using Time = std::chrono::steady_clock::time_point;

    struct State {
        bool there = false;
        std::optional<int> percent;
        double volts = 0;
        bool plugged_in = false, charging = false;
        bool too_warm = false;  // to charge it
        bool steady = false;    // the first 15 seconds can't be trusted
        std::optional<int> minutes_left;
        bool operator==(const State&) const = default;
    };

    // For each packet; it looks at a few a second.
    void reading(const chip::Packet& p, bool charging_allowed, Time now);

    const State& state() const { return state_; }
    // Not plugged in, or not for long yet: the chip then sends with less, and its attenuator is stronger.
    bool runs_on_it() const { return on_battery_; }
    bool empty() const { return empty_; }  // time to switch off
    bool weak_charger() const { return empty_ && state_.plugged_in; }

private:
    void follow_supply(const chip::Packet& p, Time now);
    void follow_empty(const chip::Packet& p);
    void follow_heat(const chip::Packet& p);
    int percent_from(const chip::Packet& p, Time now);
    std::optional<int> minutes(int percent, Time now);

    State state_;
    std::optional<Time> looked_, first_;
    std::optional<Time> strong_since_;
    Time supply_since_{};
    bool on_battery_ = true;
    bool strong_ = false;  // the charger holds the battery up by itself
    int low_ = 0;          // readings in a row
    bool empty_ = false;

    Time sending_until_{};   // a transmission makes the voltage sag, and it takes a while to come back
    bool by_volts_ = false;  // the chip has lost count of the charge
    double calm_volts_ = 0;
    std::optional<Time> above_since_;

    std::optional<Time> began_;  // this stretch on battery, for how fast this one runs down
    int began_percent_ = 0;
};
}  // namespace ox::radio
