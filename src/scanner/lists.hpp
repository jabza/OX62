#pragma once
// What can be scanned: each list as frequencies with a mode, made from what the other services know.
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace ox::scanner {
using json = nlohmann::json;

constexpr size_t longest_list = 1000;

struct Place {
    int64_t hz = 0;
    std::string mode;
    std::string name;  // of a memory or a CB channel; the others are asked when something is heard there
    int channel = 0;   // CB's number
};

struct List {
    std::string title;                            // "20m voice", as it stands after "Scanning"
    int64_t from_hz = 0, to_hz = 0, step_hz = 0;  // 0 where there's no one range
    std::vector<Place> places;
};

// all is Look "memories" of Settings. receives says whether the radio can tune there.
List memories(const json& all, const std::function<bool(int64_t)>& receives);
// The part of the band that the dial is in. Nothing outside every band.
List this_band(int64_t hz, const std::string& mode, int region);
bool on_airband(int64_t hz);
List airband();
// answer is Look "aircraft" of Stations.
List hf_aircraft(const json& answer);
// plan is Look "cb" of Stations. mode is the one chosen for this plan, or empty.
List cb(const json& plan, const std::string& mode);

// Takes out what is within 1 kHz of a birdie. They are in order, lowest first.
void leave_out(List& list, const std::vector<int64_t>& birdies);

// Frequencies with the same group read about the same while nobody is on air: the same band, heard with the
// same kind of filter.
std::string quiet_group(const Place& place, int region);
}  // namespace ox::scanner
