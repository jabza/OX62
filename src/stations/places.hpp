#pragma once
// Where the radio is: from the grid square and the country in the settings to a country, a clock and a
// region.
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"
#include "database.hpp"

namespace ox::stations {
struct Place {
    std::string grid;            // as it is in the settings
    std::optional<Position> at;  // the middle of the square, or the capital of a country chosen without one
    bool grid_known = false;     // at comes from the grid square
    bool whole_square = false;   // 4 letters: 111 km high
    bool sure = false;           // false: the country and the clock are the likeliest of several
    std::string cc, country, zone;
    std::string town, area;  // the nearest town
    int region = 1;          // the ITU region
};

// Without towns.db (null) there is only what the grid square says by itself.
Place find_place(const Database* towns, const std::string& grid, const std::string& country_code);

// "europe", "africa", "americas" or "asia": what Broadcasts > Aircraft shows first.
std::string aircraft_area(const Place& place);

struct Town {
    std::string name, area, cc, country, grid, zone;
};
// Names that begin like this, the biggest towns first. It takes two letters at least.
std::vector<Town> find_towns(const Database& towns, const std::string& text, int max);
}  // namespace ox::stations
