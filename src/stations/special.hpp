#pragma once
// Broadcasts > Special: number stations and other odd ones, as a guide of what is on and what comes next, or
// by kind.
#include <nlohmann/json.hpp>

#include "sources.hpp"

namespace ox::stations {
nlohmann::json special_list(const nlohmann::json& args, const Sources& from);
}  // namespace ox::stations
