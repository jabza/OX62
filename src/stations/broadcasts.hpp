#pragma once
// The other lists of Broadcasts: Local and Aircraft. And Volmet, for the Weather app.
#include <nlohmann/json.hpp>

#include "sources.hpp"

namespace ox::stations {
nlohmann::json local_list(const nlohmann::json& args, const Sources& from);
nlohmann::json aircraft_list(const nlohmann::json& args, const Sources& from);
nlohmann::json volmet_list(const Sources& from, bool dark);
}  // namespace ox::stations
