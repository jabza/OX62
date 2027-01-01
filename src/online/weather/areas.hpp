#pragma once
// Who sends weather charts where, and on which frequencies.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online::weather {
struct Area {
    std::string name;  // "Europe", and it's the station's too where there's only one
    Position at;       // the station's
    std::vector<int64_t> hz;
    int64_t by_night, by_day;  // where Auto goes. 0: to the timetable (plan.hpp)
};
const std::vector<Area>& areas();
const Area* area_called(const std::string& name);
const Area& nearest_area(const std::optional<Position>& you);  // the first without a place

// Where a chart on this frequency came from: {area, station}, or two empty ones.
struct Sender {
    std::string area, station;
};
Sender sender_on(int64_t hz);
}  // namespace ox::online::weather
