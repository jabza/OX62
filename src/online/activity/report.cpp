#include "report.hpp"

#include <algorithm>
#include <cstdlib>

namespace ox::online::activity {
namespace {
constexpr double kept_s = 3600, fast_clock_s = 300;
constexpr size_t most = 1000;

bool same_station(const Report& a, const Report& b) {
    return a.call == b.call && std::abs(a.hz - b.hz) <= 1000;
}
}  // namespace

bool Report::operator==(const Report& o) const {
    return call == o.call && hz == o.hz && mode == o.mode && reference == o.reference && place == o.place &&
           note == o.note && by == o.by && when == o.when && over == o.over;
}

std::vector<Report> Reports::add(std::vector<Report> some, double now) {
    std::vector<Report> changed;
    // In the order they were made, as the last one counts.
    std::stable_sort(some.begin(), some.end(), [](auto& a, auto& b) { return a.when < b.when; });
    for (Report& r : some) {
        if (r.when > now + fast_clock_s) continue;
        r.when = std::min(r.when, now);
        if (r.when <= now - kept_s) continue;
        if (add_one(r)) changed.push_back(r);
    }
    sort();
    return changed;
}

bool Reports::add_one(Report& r) {
    const auto old =
        std::find_if(all_.begin(), all_.end(), [&](const Report& x) { return same_station(x, r); });
    if (old == all_.end()) {
        all_.push_back(r);
        return true;
    }
    if (r.when < old->when) return false;
    // A hill or a park isn't lost because a later report doesn't mention it.
    if (r.reference.empty())
        r.kind = old->kind, r.reference = old->reference, r.place = old->place, r.at = old->at;
    if (r.reference == old->reference && r.place.empty()) r.place = old->place;
    if (r.reference == old->reference && !r.at) r.at = old->at;
    r.near = std::max(r.near, old->near);
    if (r == *old) return false;
    *old = r;
    return true;
}

void Reports::sort() {
    std::stable_sort(all_.begin(), all_.end(), [](auto& a, auto& b) { return a.when > b.when; });
    if (all_.size() > most) all_.resize(most);
}

bool Reports::drop_old(double now) {
    return std::erase_if(all_, [&](const Report& r) { return r.when <= now - kept_s; }) > 0;
}

void Reports::forget_near() {
    for (Report& r : all_) r.near = 0;
}

void Reports::find_near(const std::string& here,
                        const std::function<std::string(const std::string&)>& continent_of) {
    for (Report& r : all_) {
        if (r.by_continent.empty() && !r.by.empty()) r.by_continent = continent_of(r.by);
        if (!here.empty() && r.by_continent == here) r.near = r.when;
    }
}

void to_json(nlohmann::json& j, const Report& r) {
    j = {{"call", r.call},   {"hz", r.hz},
         {"mode", r.mode},   {"band", r.band},
         {"kind", r.kind},   {"reference", r.reference},
         {"place", r.place}, {"note", r.note},
         {"by", r.by},       {"by_continent", r.by_continent},
         {"when", r.when},   {"near", r.near},
         {"over", r.over},   {"lat", nullptr},
         {"lon", nullptr}};
    if (r.at) j["lat"] = r.at->lat, j["lon"] = r.at->lon;
}

void from_json(const nlohmann::json& j, Report& r) {
    const auto take = [&j](const char* name, auto& to) { j.at(name).get_to(to); };
    take("call", r.call), take("hz", r.hz), take("mode", r.mode), take("band", r.band);
    take("kind", r.kind), take("reference", r.reference), take("place", r.place), take("note", r.note);
    take("by", r.by), take("by_continent", r.by_continent), take("when", r.when), take("near", r.near);
    take("over", r.over);
    if (j.at("lat").is_number()) r.at = Position{j.at("lat").get<double>(), j.at("lon").get<double>()};
}
}  // namespace ox::online::activity
