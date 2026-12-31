#pragma once
// Stations people reported on the internet in the last hour. Anyone can write such a report, so nothing in it
// is trusted.
#include <nlohmann/json.hpp>
#include <vector>

#include "sources.hpp"

namespace ox::stations {
constexpr size_t most_spots = 1000;

// Adds reports: a newer one takes the place of an older one of the same station on the same frequency. What
// makes no sense is left out. Reports with "over" take the station off.
void add_spots(std::vector<Spot>& to, const nlohmann::json& reports, time_t now);
// Takes off what is more than an hour old. Whether there was any.
bool drop_old_spots(std::vector<Spot>& spots, time_t now);
nlohmann::json spot_list(const nlohmann::json& args, const std::vector<Spot>& spots, int region);
}  // namespace ox::stations
