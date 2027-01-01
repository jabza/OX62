#include "sources.hpp"

#include <algorithm>
#include <map>

#include "common/bands.hpp"
#include "text.hpp"

namespace ox::stations {
namespace {
// A station with several frequencies becomes one entry.
class Gathering {
public:
    explicit Gathering(std::vector<Entry>& to) : to_(to) { to_.clear(); }
    void add(const std::string& kind, const std::string& id, const std::string& name, const std::string& text,
             Time time) {
        const auto [it, added] = known_.try_emplace(kind + ":" + id, to_.size());
        if (added) {
            Entry e{it->first, kind, name, "", "", "", text, plain(name), "", {}};
            e.search = e.sort + " " + plain(text);
            to_.push_back(std::move(e));
        }
        to_[it->second].times.push_back(std::move(time));
    }

private:
    std::vector<Entry>& to_;
    std::map<std::string, size_t> known_;
};

Time always(int64_t hz, const std::string& mode, bool here) {
    Time t;
    t.hz = hz;
    t.mode = mode;
    // These have no place of their own: either they are for here or they aren't.
    t.km = here ? 1000 : unknown_km;
    return t;
}
}  // namespace

std::string mark_mode(const Mark& m, int region) {
    if (m.kind == "digital") return "usb-d";
    if (m.kind == "cw") return "cw";
    if (m.name == "AM calling") return "am";
    if (m.name == "FM calling") return "fm";
    const Part* part = part_at(m.hz, region);
    return part ? mode_name(usual_mode(*part)) : "usb";
}

void Sources::gather() {
    Gathering all(others);
    for (const Memory& m : memories)
        all.add("memory", std::to_string(m.id), m.name, "", always(m.hz, m.mode, true));
    for (const LocalStation& l : local) {
        Time t = always(l.hz, l.fm() ? "wfm" : "am", true);
        t.km = 100 * (5 - l.bars());  // the stronger, the nearer
        t.part_day = l.hours;
        t.transmitter = l.from;
        all.add("local", l.name, l.name, "", std::move(t));
    }
    for (const Family& f : timetable.families())
        for (int64_t hz : f.hz)
            all.add(f.kind == "volmet" ? "volmet" : "aircraft", f.name, f.name, f.area,
                    always(hz, "usb", f.areas.find(aircraft_area) != std::string::npos));
    for (const Mark& m : timetable.marks()) {
        if (m.regions.find(static_cast<char>('0' + region)) == std::string::npos) continue;
        all.add(m.kind == "digital" ? "digital" : "calling", m.name, m.name, "",
                always(m.hz, mark_mode(m, region), true));
    }
    for (const CbChannel& c : cb->channels)
        all.add("cb", std::to_string(c.n), "CB " + std::to_string(c.n), c.used_for,
                always(c.hz, c.mode, true));
    for (const Spot& s : spots) all.add("activity", s.call, s.call, s.place, always(s.hz, s.mode, false));
    for (Entry& e : others)
        std::sort(e.times.begin(), e.times.end(), [](const Time& a, const Time& b) { return a.hz < b.hz; });
}
}  // namespace ox::stations
