#pragma once
// One station, whichever list it comes from, so that a question can be put to all of them at once.
#include <limits>
#include <string>
#include <vector>

#include "calendar.hpp"
#include "common/geo.hpp"

namespace ox::stations {
// How far away something counts as when it isn't known: fairly far, but not the other side of the world.
constexpr double unknown_km = 3000;

// A frequency, and when it is on.
struct Time {
    int64_t hz = 0;
    std::string mode;      // "am"
    bool digital = false;  // the station sends DRM there, which this radio can't make into sound
    bool sure = true;      // false: no fixed times
    Hours hours;           // from the first line's start to the last one's stop
    std::vector<int>
        lines;          // those of the timetable it is made of; none for the other lists, which are always on
    char part_day = 0;  // 'D' or 'N': only while the sun is up or down at the transmitter
    Position transmitter;
    double km = unknown_km;  // from here to the middle of the area it is meant for

    bool for_here() const { return km < unknown_km; }
};

struct Entry {
    std::string id;    // the same from one start and one list to the next: "Shannon Volmet/IRL", "memory:12"
    std::string kind;  // as in names.hpp
    std::string name;
    std::string itu;  // the timetable's code for its country
    std::string iso, country;
    std::string text;         // what you hear, a sentence; mostly empty
    std::string sort;         // what it is sorted by
    std::string search;       // the words it is found by
    std::vector<Time> times;  // lowest frequency first
};
}  // namespace ox::stations
