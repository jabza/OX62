#pragma once
// The lists of countries and time zones to choose from, out of the files that come with the time zones.
#include "common/bus.hpp"

namespace ox::system {
json countries();   // [{value: "GB", label: "United Kingdom"}, …], by name
json time_zones();  // [{value: "Europe/London", label: "London, United Kingdom"}, …], by town
bool is_time_zone(const std::string& name);
}  // namespace ox::system
