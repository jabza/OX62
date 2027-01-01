#include "counts.hpp"

#include <algorithm>

namespace ox::online::activity {
namespace {
constexpr size_t most = 20'000;
}

void Skimmers::add(const std::vector<Skimmed>& some, double now) {
    for (const Skimmed& s : some) {
        double& last = last_[{s.band, s.call}];
        last = std::max(last, s.when);
    }
    drop_old(now);
    if (last_.size() > most) last_.clear();
}

void Skimmers::drop_old(double now) {
    std::erase_if(last_, [&](const auto& x) { return x.second <= now - counted_s; });
}

std::map<std::string, std::set<std::string>> Skimmers::stations(double now) const {
    std::map<std::string, std::set<std::string>> all;
    for (const auto& [who, last] : last_)
        if (last > now - counted_s) all[who.first].insert(who.second);
    return all;
}

Counted count(const std::vector<Report>& reports, const Skimmers& skimmers, bool near, Callsigns& callsigns,
              double now) {
    auto all = skimmers.stations(now);
    std::map<std::pair<std::string, std::string>, Position> exact;  // a hill or a park has its own place
    for (const Report& r : reports) {
        if ((near ? r.near : r.when) <= now - counted_s) continue;
        all[r.band].insert(r.call);
        if (r.at) exact[{r.band, r.call}] = *r.at;
    }
    Counted c;
    std::map<std::string, std::map<std::pair<double, double>, int>> places;
    for (const auto& [band, calls] : all) {
        c.stations[band] = static_cast<int>(calls.size());
        for (const std::string& call : calls) {
            const Owner* owner = callsigns.find(call);
            const auto own = exact.find({band, call});
            const std::optional<Position> at = own != exact.end() ? std::optional(own->second)
                                               : owner            ? owner->middle
                                                                  : std::nullopt;
            if (at) ++places[band][{at->lat, at->lon}];
        }
    }
    for (const auto& [band, spots] : places)
        for (const auto& [at, stations] : spots) c.places.push_back({band, {at.first, at.second}, stations});
    return c;
}
}  // namespace ox::online::activity
