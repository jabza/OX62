#include "broadcasts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>

#include "find.hpp"

namespace ox::stations {
namespace {
constexpr float too_weak_db =
    20;  // another transmitter of a station, so much weaker than its best one, isn't listed

const char* hours_name(char hours) {
    return hours == 'D' ? "day" : hours == 'N' ? "night" : "";
}

// The station on the air within 500 Hz, by name.
std::string heard_at(int64_t hz, const Sources& from) {
    const Line* best = nullptr;
    for (const Line& l : from.timetable.between(hz - 500, hz + 500))
        if (l.on && l.sure && !l.behind && (!best || std::abs(l.hz - hz) < std::abs(best->hz - hz)))
            best = &l;
    return best ? from.timetable.stations()[static_cast<size_t>(best->station)].name : "";
}

std::string family_title(const Family& f) {
    const std::string what = f.kind == "volmet"   ? "Aviation weather"
                             : f.kind == "mwara"  ? "Air traffic control"
                             : f.kind == "common" ? "Search and rescue"
                                                  : "Airlines' own";
    return f.area.empty() ? what : what + ", " + f.area;
}

// Weather broadcasts that take turns speak for 5 minutes each.
constexpr int turn_minutes = 5;

// When a line begins to speak next. 0: it is speaking.
time_t next_turn(const Line& l, const Sources& from) {
    const time_t now = from.now.now();
    time_t start = from.timetable.start(l, from.now, now);
    if (l.slots.empty()) return start <= now ? 0 : start;
    while (start) {
        const time_t stop = start + l.hours.minutes() * 60;
        time_t first = 0;
        for (time_t hour = std::max(start, now - turn_minutes * 60) / 3600 * 3600; hour < stop && !first;
             hour += 3600)
            for (size_t i = 0; i + 1 < l.slots.size(); i += 3) {
                const time_t at = hour + std::atoi(l.slots.c_str() + i) * 60;
                if (at >= start && at < stop && at + turn_minutes * 60 > now && (!first || at < first))
                    first = at;
            }
        if (first) return first <= now ? 0 : first;
        start = from.timetable.start(l, from.now, stop);
    }
    return 0;
}

struct Weather {
    const Entry* entry;
    double km;
    std::vector<std::pair<const Line*, time_t>> lines;  // with next_turn()
};

size_t best_of(const Weather& w, double best_hz) {
    size_t best = 0;
    for (size_t i = 1; i < w.lines.size(); ++i) {
        const auto key = [&](size_t n) {
            const auto& [l, next] = w.lines[n];
            return std::tuple(!l->on, l->on ? 0 : next,
                              std::abs(std::log(static_cast<double>(l->hz) / best_hz)));
        };
        if (key(i) < key(best)) best = i;
    }
    return best;
}
}  // namespace

json local_list(const json& args, const Sources& from) {
    const std::string part = args.value("part", "all");
    const bool on_air = args.value("on_air", false);
    std::map<std::string, float> strongest;
    for (const LocalStation& l : from.local) {
        const auto it = strongest.try_emplace((l.fm() ? "fm " : "am ") + l.name, l.field).first;
        it->second = std::max(it->second, l.field);
    }
    std::vector<const LocalStation*> list;
    bool part_time = false;
    for (const LocalStation& l : from.local) {
        if ((part == "fm" && !l.fm()) || (part == "am" && l.fm())) continue;
        if (l.field < strongest[(l.fm() ? "fm " : "am ") + l.name] - too_weak_db) continue;
        part_time |= l.hours != 0;
        if (!on_air || l.on(from.now.now())) list.push_back(&l);
    }
    std::sort(list.begin(), list.end(), [](const LocalStation* a, const LocalStation* b) {
        return std::tuple(!a->fm(), -a->field, a->hz) < std::tuple(!b->fm(), -b->field, b->hz);
    });
    json rows = json::array();
    for (const LocalStation* l : list)
        rows.push_back({{"hz", l->hz},
                        {"name", l->name},
                        {"mode", l->fm() ? "wfm" : "am"},
                        {"bars", l->bars()},
                        {"on", l->on(from.now.now())},
                        {"hours", hours_name(l->hours)}});
    return {{"part_time", part_time}, {"stations", std::move(rows)}};
}

json aircraft_list(const json& args, const Sources& from) {
    const std::string area = args.value("area", from.aircraft_area);
    json families = json::array();
    for (const Family& f : from.timetable.families()) {
        if (area != "all" && f.areas.find(area) == std::string::npos) continue;
        json freqs = json::array();
        for (int64_t hz : f.hz) freqs.push_back({{"hz", hz}, {"on", heard_at(hz, from)}});
        families.push_back({{"code", f.code},
                            {"name", family_title(f)},
                            {"short", f.name},
                            {"kind", f.kind},
                            {"here", f.areas.find(from.aircraft_area) != std::string::npos},
                            {"freqs", std::move(freqs)}});
    }
    return {{"area", area}, {"families", std::move(families)}};
}

json volmet_list(const Sources& from, bool dark) {
    std::vector<Weather> all;
    for (const Entry& e : from.timetable.stations()) {
        if (e.kind != "volmet") continue;
        Weather w{&e, unknown_km, {}};
        for (const Time& t : e.times)
            for (int i : t.lines) {
                const Line& l = from.timetable.lines()[static_cast<size_t>(i)];
                w.km = l.km_from;
                w.lines.emplace_back(&l, next_turn(l, from));
            }
        all.push_back(std::move(w));
    }
    std::stable_sort(all.begin(), all.end(), [](const Weather& a, const Weather& b) { return a.km < b.km; });
    json rows = json::array();
    for (const Weather& w : all) {
        json freqs = json::array();
        for (const auto& [l, next] : w.lines) {
            Time t;
            t.hz = l->hz;
            t.mode = l->mode;
            t.hours = l->hours;
            t.lines = {static_cast<int>(l - from.timetable.lines().data())};
            json f = time_json(t, from, from.now);
            f["on"] = l->on && !next;
            f["next"] = next;
            freqs.push_back(std::move(f));
        }
        const std::string& name = w.entry->name;
        const size_t end = name.find(" Volmet");
        rows.push_back({{"id", w.entry->id},
                        {"name", end == std::string::npos ? name : name.substr(0, end)},
                        {"iso", w.entry->iso},
                        {"country", w.entry->country},
                        {"best", best_of(w, dark ? 5.5e6 : 8.9e6)},
                        {"freqs", std::move(freqs)}});
    }
    return rows;
}
}  // namespace ox::stations
