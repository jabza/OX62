#pragma once
// HFDL's ground stations and their frequencies. From OpenX6X00's src/hfdl.c (LGPL-2.1-or-later).
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::digital {
struct GroundStation {
    int id;
    std::string name;  // "Shannon, Ireland"
    Position place;
    std::vector<int> khz;  // the dial in USB, lowest first
};

const std::vector<GroundStation>& ground_stations();
const GroundStation* ground_station(int id);
const GroundStation& nearest_ground_station(const Position* here);  // Shannon when nobody knows where we are

// Its frequencies, from the one to begin with upwards and round: near 10 MHz by day, near 6 MHz by night.
std::vector<int> best_first(const GroundStation& station, bool day);

// "NW": from here to there, by the shortest way.
std::string direction(const Position& here, const Position& there);
}  // namespace ox::digital
