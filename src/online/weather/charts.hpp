#pragma once
// The weather charts that came in, for 3 days. Each is a file of Digital's; here is what it shows, who sent
// it, and which of two copies is the better one.
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "plan.hpp"

namespace ox::online::weather {
using json = nlohmann::json;

struct Chart {
    int id = 0;
    std::string file;
    double time = 0;  // when it began, UTC
    int64_t hz = 0;   // the station's own frequency
    int mark = 0;     // how clear it is, 0 to 100
    int lines = 0;
    std::string area, station, title;  // the title is empty when the plan doesn't know it
    int kind = -1;                     // in chart_kinds()
    std::string name, note;            // the person's
};

// What Digital says of a chart, as soon as some of it is there. Nothing when it makes no sense.
std::optional<Chart> chart_from(const json& digital_says);

class Charts {
public:
    // One that has ended. false: it's too short, or there is a better copy already.
    bool add(Chart chart);
    bool forget(const std::string& file);
    bool drop_old(double now);
    Chart* find(const std::string& file);
    const std::vector<Chart>& all() const { return all_; }  // the newest first

    // The list on the screen: [{name, next, best, charts}], one row for each kind of chart. Without a
    // timetable for that area, one for each chart. best: which of `charts` to show first, as the newest isn't
    // always readable.
    json rows(const std::string& area, double now) const;

    json kept() const;
    void bring_back(const json& kept);

private:
    std::vector<Chart> all_;
    int id_ = 0;
    std::string last_;  // Digital goes on saying the last one, also after it was deleted here
};
}  // namespace ox::online::weather
