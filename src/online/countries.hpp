#pragma once
// Which continent a country is on, and where about. Stations knows countries by callsign; this is for those
// that are only known by their two letters.
#include <optional>
#include <string>

#include "common/geo.hpp"

namespace ox::online {
struct Country {
    const char* iso;        // "GB"
    const char* continent;  // "EU", as HamQTH has them: AF AN AS EU NA OC SA
    Position middle;
};

// Null for one that isn't in the list. Of a country on two continents, like Russia, it's the main part.
const Country* country_by_code(const std::string& iso);
// Where somebody in that country is who is at this place. Without the place, the main part counts, and for a
// country that isn't in the list the one nearest to the place. Empty when nothing is known.
std::string continent_of(const std::string& iso, const std::optional<Position>& at);
}  // namespace ox::online
