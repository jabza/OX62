#pragma once
// The FM and AM stations a place can hear, worked out from where the transmitters are, their power, height
// and aerial.
#include <string>
#include <vector>

#include "common/geo.hpp"
#include "database.hpp"

namespace ox::stations {
struct LocalStation {
    int64_t hz = 0;
    std::string name;
    float field = 0;  // dBuV/m
    char hours = 0;   // 'D' by day only, 'N' by night only, 0 round the clock
    Position from;    // the transmitter: its day is what counts

    bool fm() const { return hz >= 30'000'000; }
    int bars() const;  // 1 to 4
    bool on(time_t now) const { return !hours || sun_up(from, now) == (hours == 'D'); }
};

// Lowest frequency first. whole_square: only a 4 letter grid square is known, which is 111 km high.
std::vector<LocalStation> local_stations(const Database& db, const Position& place, bool whole_square);
}  // namespace ox::stations
