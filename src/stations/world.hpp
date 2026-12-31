#pragma once
// For the tests: the lists of test_lists.py at a place and a time.
#include "lists.hpp"
#include "places.hpp"
#include "sources.hpp"

namespace ox::stations {
// Thursday 31 December 2026, 10:20 UTC.
constexpr time_t picture_time = 1798712400;

struct World {
    explicit World(const std::string& grid, time_t now = picture_time, const std::string& folder = TEST_LISTS)
        : db(folder + "/stations.db"), towns(folder + "/towns.db"), place(find_place(&towns, grid, "")) {
        s.timetable = Timetable(db);
        s.region = place.region;
        s.aircraft_area = aircraft_area(place);
        s.timetable.set_place(place.at);
        if (place.at) s.local = local_stations(db, *place.at, place.whole_square);
        set_time(now);
        s.gather();
    }
    void set_time(time_t now) {
        s.now.set(now);
        s.timetable.set_time(s.now);
    }
    Database db, towns;
    Place place;
    Sources s;
};
}  // namespace ox::stations
