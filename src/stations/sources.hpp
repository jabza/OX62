#pragma once
// Everything the answers are made from, as it is now and here.
#include <optional>
#include <string>
#include <vector>

#include "calendar.hpp"
#include "cb.hpp"
#include "entry.hpp"
#include "local.hpp"
#include "timetable.hpp"

namespace ox::stations {
struct Memory {
    int id = 0;
    int64_t hz = 0;
    std::string name, mode;
};

// A station somebody reported on the internet.
struct Spot {
    std::string call;
    int64_t hz = 0;
    std::string mode;  // "cw", "lsb", "usb", "am", "fm" or "digital"
    std::string kind, reference, place, note, by;
    int64_t time = 0;
};

// A false signal that the radio makes itself.
struct Birdie {
    int64_t hz = 0;
    std::optional<double> dbm;  // how strong it was when it was found
};

struct Sources {
    std::vector<Memory> memories;
    std::vector<LocalStation> local;
    Timetable timetable;
    std::vector<Spot> spots;
    std::vector<Birdie> birdies;        // lowest first
    const CbPlan* cb = &cb_plans()[0];  // the country's own
    int region = 1;                     // the ITU region
    std::string aircraft_area;          // "europe", "africa", "americas" or "asia"
    Calendar now;

    // All but the timetable's stations, as entries like those. Made again by gather() when one of the lists
    // changes.
    std::vector<Entry> others;
    void gather();
};

// The mode to listen in on a calling frequency or a digital mode's.
std::string mark_mode(const Mark& m, int region);
}  // namespace ox::stations
