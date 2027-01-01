#pragma once
// Ideas out of what Stations answers, and out of the band plan. What doesn't fit, or can't be tuned to, is
// left out.
#include <nlohmann/json.hpp>

#include "../online.hpp"
#include "idea.hpp"

namespace ox::online::explore {
Ideas from_broadcasts(const json& find, double now);  // find {kinds: ["broadcast"], on: "now"}
Ideas from_utility(const json& find);                 // find {kinds: ["utility"], on: "now"}
Ideas from_digital(const json& find);                 // find {kinds: ["digital"]}
Ideas from_special(const json& special);              // special {view: "guide"}
Ideas from_volmet(const json& volmet);
Ideas from_aircraft(const json& aircraft, const std::optional<Position>& home);
Ideas from_local(const json& local);                              // the two strongest
Ideas from_reports(const json& activity, const json& countries);  // and Stations' `country_of` for them

// Voices and Morse on each ham band.
Ideas from_ham_bands(int region);

// The language of most people in a country, as Stations calls it, or empty. English isn't in here, as it's
// always asked for.
std::string language_of(const std::string& country_code);
}  // namespace ox::online::explore
