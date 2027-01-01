#pragma once
// The forecast for each band in a word, by day and by night: how many of the places that the 18 beacons stand
// on would hear you.
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "../sky/voacap.hpp"
#include "common/geo.hpp"

namespace ox::online::bands {
// "good", "fair", "poor", or "none" when it can't be said.
struct Words {
    std::string day = "none", night = "none";            // all over the world
    std::string near_day = "none", near_night = "none";  // up to 4,000 km away
};

// What the forecast is asked for. Its method covers 2 to 30 MHz, so 160m and 6m have none.
const std::vector<std::string>& outlook_bands();
std::vector<Circuit> outlook_circuits(const Position& home);

// signals are the answer for all of them, for each hour of a day in this month.
std::map<std::string, Words> outlook(const Signals& signals, const Position& home, double watts, int year,
                                     int month);
}  // namespace ox::online::bands
