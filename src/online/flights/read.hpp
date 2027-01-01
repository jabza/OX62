#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// The rules here (what is shown of an aircraft, how wide to ask, how old a position may be) are from
// rootfs/usr/sbin/x6100-flights of OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or
// later. Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in
// January 2027. It came from condoruy's CX8ANM edition.
//
// The aircraft in an answer of adsb.lol, and where they are from you.
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online::flights {
using json = nlohmann::json;

struct Aircraft {
    std::string id, call, reg, type, name;  // "4CA2B1", "BAW123", "G-XXXX", "A35K", "AIRBUS A-350-1000"
    Position at;
    std::optional<int> feet, knots, track, feet_a_minute;
    bool on_ground = false, emergency = false;
    std::string squawk;
};

// Nothing when it isn't such an answer. Those whose position is too old are left out.
std::optional<std::vector<Aircraft>> read_aircraft(const std::string& body);

// Those within so many km of you, the nearest first and at most 200, each as Flights offers it.
json around(const std::vector<Aircraft>& all, const Position& you, double km);

// What the site is asked, with your place only to a tenth of a degree and a circle that is wider by as much:
// "/v2/point/51.5/-0.1/59".
std::string question_for(const Position& you, double km);
}  // namespace ox::online::flights
