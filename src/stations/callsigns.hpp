#pragma once
// The country a callsign belongs to.
#include <optional>
#include <string>

#include "common/geo.hpp"
#include "database.hpp"

namespace ox::stations {
struct CallsignCountry {
    std::string prefix, name, iso, continent;
    int cq = 0, itu = 0;  // the zones
    Position middle;
};

// Nothing for a ship, an aircraft, a CB callsign, or one that no country has.
std::optional<CallsignCountry> country_of(const Database& db, const std::string& callsign);
}  // namespace ox::stations
