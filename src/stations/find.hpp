#pragma once
// Questions about stations in general: which ones there are, when, where from, and which frequency to try
// first.
#include <nlohmann/json.hpp>

#include "sources.hpp"

namespace ox::stations {
using json = nlohmann::json;

// docs/services.md says what they take and answer.
json find(const json& args, const Sources& from);
json one_station(const json& args, const Sources& from);
// Broadcasts > Global: the timetable's stations A to Z, and the countries that have some.
json global_list(const json& args, const Sources& from);
json country_list(const json& args, const Sources& from);

bool is_on(const Time& t, const Sources& from, const Calendar& at);
// When it starts next. 0 when that isn't known, and when it never stops.
time_t next_start(const Time& t, const Sources& from, const Calendar& at);
json time_json(const Time& t, const Sources& from, const Calendar& at);
}  // namespace ox::stations
