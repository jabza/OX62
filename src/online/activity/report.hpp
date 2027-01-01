#pragma once
// Somebody reported on the air, and all those of the last hour.
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online::activity {
struct Report {
    std::string call;
    int64_t hz = 0;
    std::string mode;                    // "cw", "lsb", "usb", "am", "fm" or "digital"
    std::string band;                    // "20m"
    std::string kind, reference, place;  // of a hill, a park and so on: "park", "DE-0123", its name
    std::string note;                    // what whoever reported it wrote
    std::string by, by_continent;        // who that was; the continent is empty when it isn't known
    double when = 0;                     // UTC
    double near = 0;                     // the last time somebody on your own continent reported it, or 0
    std::optional<Position> at;          // of the hill or the park
    bool over = false;  // it has stopped. Kept, so that an older report doesn't bring it back

    bool operator==(const Report&) const;
};

void to_json(nlohmann::json& j, const Report& r);
void from_json(const nlohmann::json& j, Report& r);  // of what to_json made

class Reports {
public:
    // Newest wins: the same callsign within 1 kHz is one station. Answers those that are new or different.
    std::vector<Report> add(std::vector<Report> some, double now);
    // true when there were any.
    bool drop_old(double now);
    // Finds out where each was heard. continent_of answers for a callsign, and "" when it isn't known yet.
    void forget_near();
    void find_near(const std::string& here,
                   const std::function<std::string(const std::string&)>& continent_of);

    // Newest first, and with those that have stopped.
    const std::vector<Report>& all() const { return all_; }

private:
    bool add_one(Report& r);
    void sort();
    std::vector<Report> all_;
};
}  // namespace ox::online::activity
