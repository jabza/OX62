#pragma once
// Aircraft as adsb.lol writes them, with an invented one in every place.
#include <nlohmann/json.hpp>
#include <string>

namespace ox::online::flights {
using json = nlohmann::json;

inline json plane(const std::string& id, double lat, double lon, const json& more = json::object()) {
    json a{{"hex", id},           {"type", "adsb_icao"}, {"flight", "XYZ123  "},
           {"r", "1Q-ABC"},       {"t", "A20N"},         {"desc", "AIRBUS A-320neo"},
           {"alt_baro", 10300},   {"alt_geom", 10550},   {"gs", 302.4},
           {"track", 135.2},      {"baro_rate", -896},   {"squawk", "2037"},
           {"emergency", "none"}, {"lat", lat},          {"lon", lon},
           {"seen_pos", 1.2},     {"seen", 0.3},         {"messages", 12345}};
    for (const auto& [name, value] : more.items())
        if (value.is_null())
            a.erase(name);
        else
            a[name] = value;
    return a;
}

inline std::string sky(const json& planes) {
    return json{{"ac", planes}, {"msg", "No error"}, {"now", 1798747200000}, {"total", planes.size()}}.dump();
}
}  // namespace ox::online::flights
