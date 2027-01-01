#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// From when the weather is called bad is from rootfs/usr/sbin/x6100-meteo of OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later. Section 3 of that licence allows the
// GPL instead, and here it's version 3. Changed for OX62 in January 2027. It came from condoruy's CX8ANM
// edition.
//
// The forecast of Open-Meteo: what it's asked, what is read of its answer, and what to take care of.
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

#include "common/geo.hpp"

namespace ox::online::weather {
using json = nlohmann::json;

// To a tenth of a degree, which is about 11 km.
Position rounded(const Position& you);
std::string question_for(const Position& you);

// {now, days, offset_s}, with now and days as Weather offers them, and null for each figure that is missing
// or can't be. offset_s: what the clocks there are ahead of UTC. Nothing when it isn't a forecast.
std::optional<json> read_forecast(const std::string& body);

// Takes out the days that are over, and with the last of them `now` as well.
void drop_past(json& forecast, double utc);

// The worst of today and tomorrow, or of the days after when those are fine: {what, day (0 is today), value,
// serious}, or null.
json take_care(const json& days);
}  // namespace ox::online::weather
