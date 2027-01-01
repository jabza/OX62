#pragma once
// Answers by hand, in the sites' own formats.
#include <cstdio>
#include <ctime>
#include <nlohmann/json.hpp>
#include <string>

namespace ox::online::activity {
using json = nlohmann::json;

inline std::string iso(double utc) {
    const time_t t = static_cast<time_t>(utc);
    char text[40];
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", gmtime(&t));
    return text;
}

// One of www.hamqth.com/api/v2/spots
inline json spot(const std::string& call, double khz, double utc, const json& mode = "CW",
                 const std::string& note = "", const std::string& by = "1Q5XYZ") {
    return {{"spotter", by},          {"dxcall", call},    {"freq", khz},      {"band", "20M"},
            {"mode", mode},           {"comment", note},   {"time", iso(utc)}, {"dxcc", 230},
            {"country", "Somewhere"}, {"continent", "EU"}, {"lotw", false},    {"eqsl", true}};
}
inline std::string hamqth(const json& spots) {
    return json{{"spots", spots}}.dump();
}

// One of spothole.app/api/v3/spots
inline json place(const std::string& call, double hz, double utc, const std::string& activity,
                  const std::string& id, const std::string& name, const json& lat = nullptr,
                  const json& lon = nullptr) {
    return {{"dx_call", call},
            {"dx_continent", "EU"},
            {"de_call", "1Q5XYZ"},
            {"de_continent", "EU"},
            {"mode", "SSB"},
            {"mode_type", "PHONE"},
            {"freq", hz},
            {"band", "20m"},
            {"comment", "tnx"},
            {"qrt", false},
            {"activities", {activity}},
            {"time", utc + 0.25},
            {"activity_refs",
             {{{"activity", activity},
               {"id", id},
               {"name", name},
               {"ref_type", nullptr},
               {"latitude", lat},
               {"longitude", lon}}}},
            {"source", activity}};
}

// One of www.hamqth.com/api/v2/rbn
inline json skimmed(const std::string& call, double khz, double age) {
    return {{"dxcall", call}, {"band", "20M"}, {"mode", "CW"},
            {"freq", khz},    {"age", age},    {"skimmers", {{{"call", "1Q5XYZ"}, {"snr", 12}}}}};
}
}  // namespace ox::online::activity
