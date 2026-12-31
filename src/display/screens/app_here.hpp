#pragma once
// Holding APP: the app for where the radio is tuned.
#include <cstdint>
#include <string>

#include "../services.hpp"

namespace ox {
class Display;

struct AppPlace {
    std::string app, at;  // as Display::open_app() takes them
    bool operator==(const AppPlace&) const = default;
};
// station is Stations' `name` of this frequency, with the kinds of station_kinds only. spots are its `names`
// of kind "digital" inside the filter. No app when none fits.
AppPlace app_here(int64_t hz, const std::string& mode, int region, const json& station, const json& spots);
extern const json station_kinds;

void open_app_here(Display& display);
}  // namespace ox
