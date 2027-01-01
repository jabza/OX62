#pragma once
// The ship warnings that came in, for 3 days, and which of them were opened. Digital reads them, and only has
// them as long as it runs.
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace ox::online::weather {
using json = nlohmann::json;

class Ships {
public:
    // Digital's list, and the channel the radio was on: 518000, 490000 or 4209500. Whether anything is new.
    bool take(const json& warnings, int64_t channel_hz);
    bool opened(int id);
    bool drop_old(double now);
    json list() const;  // the newest first, as Weather offers them

    json kept() const { return all_; }
    void bring_back(const json& kept);

private:
    json all_ = json::array();  // the newest first
    int id_ = 0;
};
}  // namespace ox::online::weather
