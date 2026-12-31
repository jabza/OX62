#pragma once
// Places on the earth: grid squares, distances, ITU regions, and whether the sun is up.
#include <ctime>
#include <optional>
#include <string>

namespace ox {
struct Position {
    double lat = 0, lon = 0;  // degrees, north and east are positive
};

// The middle of a grid square of 2, 4, 6 or 8 characters, like "IO91WM". Nothing if it isn't one.
std::optional<Position> grid_position(const std::string& grid);
// The 6 character grid square a place is in.
std::string grid_of(const Position& p);

double km_between(const Position& a, const Position& b);

// Which of the three regions of the world's band plans a place is in: 1 Europe, Africa and Russia, 2 the
// Americas, 3 Asia and the Pacific.
int itu_region(const Position& p);

// Good to a minute or two.
bool sun_up(const Position& p, time_t t);
}  // namespace ox
