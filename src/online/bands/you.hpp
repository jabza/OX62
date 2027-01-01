#pragma once
// What your own radio hears on each band: different callsigns in the last hour, whichever app read them.
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online::bands {
struct HeardHere {
    std::set<std::string> calls;
    double last = 0;  // UTC
    std::optional<double> farthest_km;
    std::vector<Position> places;  // each once
};

class You {
public:
    // Rows of the Logbook's `heard`. What a person wrote down doesn't count, and neither does a row they have
    // corrected or named: who knows what the radio had read.
    void add(const nlohmann::json& rows, double since);
    const std::map<std::string, HeardHere>& bands() const { return bands_; }

private:
    std::map<std::string, HeardHere> bands_;
};
}  // namespace ox::online::bands
