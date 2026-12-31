// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/special_stations.c: names no author

// The rules are those of OpenX6X00's src/special_stations.c.
#include "special.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>

#include "find.hpp"

namespace ox::stations {
namespace {
constexpr time_t day_s = 86400;
constexpr std::array kinds{"numbers", "military", "marker", "jammer", "time", "other"};

// In the order of the guide.
enum class When { on, next, all_day, no_times };
constexpr std::array when_names{"on", "next", "all_day", "no_times"};

struct Row {
    size_t station;
    When when;
    time_t start = 0, stop = 0;
    std::vector<Time> times;  // the station's frequencies then
    size_t best = 0;
};

const Line& line(const Sources& from, int i) {
    return from.timetable.lines()[static_cast<size_t>(i)];
}

// Of several frequencies the one nearest 8 MHz is the easiest to hear at any time of the day.
void choose_best(Row& r) {
    const auto off = [](const Time& t) { return std::abs(std::log(static_cast<double>(t.hz) / 8e6)); };
    const auto best = std::min_element(r.times.begin(), r.times.end(),
                                       [&](const Time& a, const Time& b) { return off(a) < off(b); });
    r.best = static_cast<size_t>(best - r.times.begin());
}

void add_frequency(Row& r, const Time& of, int line) {
    if (!r.times.empty() && r.times.back().hz == of.hz) {
        r.times.back().lines.push_back(line);
        return;
    }
    r.times.push_back(of);
    r.times.back().lines.assign(1, line);
}

// On at every minute of the next 24 hours, on one frequency or by turns.
bool round_the_clock(const Special& s, const Sources& from) {
    std::bitset<1440> on;
    const time_t now = from.now.now() / 60 * 60;
    for (const Time& t : s.times)
        for (int i : t.lines) {
            const Line& l = line(from, i);
            const time_t length = l.hours.minutes() * 60;
            for (time_t at = from.timetable.start(l, from.now, now); at && at < now + day_s;
                 at = from.timetable.start(l, from.now, at + length))
                for (time_t m = std::max(at, now); m < std::min(at + length, now + day_s); m += 60)
                    on.set(static_cast<size_t>((m - now) / 60));
        }
    return on.all();
}

// What a station does now and until a moment, a row for each start.
class Planner {
public:
    Planner(const Sources& from, std::vector<Row>& rows) : from_(from), rows_(rows) {}

    // In the guide: every start in the next 24 hours, or the first one after that. Otherwise only the first.
    void add(size_t station, bool guide) {
        const Special& s = from_.timetable.specials()[station];
        const size_t begin = rows_.size();
        time_t first = 0;
        for_each_line(s, [&](const Time&, int i) {
            const time_t at = from_.timetable.start(line(from_, i), from_.now, now_);
            if (at && (!first || at < first)) first = at;
        });
        if (!first) {
            add_without_times(station);
        } else if (round_the_clock(s, from_)) {
            Row r{station, When::all_day, 0, 0, {}, 0};
            for_each_line(s, [&](const Time& t, int i) {
                if (line(from_, i).sure && from_.now.on(line(from_, i).hours)) add_frequency(r, t, i);
            });
            keep(std::move(r));
        } else {
            for_each_line(s, [&](const Time& t, int i) {
                add_starts(station, begin, t, i, guide ? now_ + day_s : 0, first);
            });
        }
        for (size_t i = begin; i < rows_.size(); ++i) choose_best(rows_[i]);
    }

private:
    template <class F>
    static void for_each_line(const Special& s, F fn) {
        for (const Time& t : s.times)
            for (int i : t.lines) fn(t, i);
    }
    void keep(Row r) {
        if (!r.times.empty()) rows_.push_back(std::move(r));
    }
    void add_without_times(size_t station) {
        Row r{station, When::no_times, 0, 0, {}, 0};
        for_each_line(from_.timetable.specials()[station], [&](const Time& t, int i) {
            if (!line(from_, i).sure) add_frequency(r, t, i);
        });
        keep(std::move(r));
    }
    void add_starts(size_t station, size_t begin, const Time& t, int i, time_t until, time_t first) {
        const Line& l = line(from_, i);
        const time_t length = l.hours.minutes() * 60;
        for (time_t at = from_.timetable.start(l, from_.now, now_); at && (at < until || at == first);
             at = from_.timetable.start(l, from_.now, at + length)) {
            auto r = std::find_if(rows_.begin() + static_cast<std::ptrdiff_t>(begin), rows_.end(),
                                  [&](const Row& x) { return x.start == at; });
            if (r == rows_.end()) {
                rows_.push_back({station, at <= now_ ? When::on : When::next, at, at + length, {}, 0});
                r = rows_.end() - 1;
            }
            r->stop = std::max(r->stop, at + length);
            add_frequency(*r, t, i);
        }
    }

    const Sources& from_;
    std::vector<Row>& rows_;
    time_t now_ = from_.now.now();
};

json row_json(const Row& r, const Sources& from) {
    const Special& s = from.timetable.specials()[r.station];
    const Country country = from.timetable.country(s.itu);
    json freqs = json::array();
    for (const Time& t : r.times) freqs.push_back(time_json(t, from, from.now));
    const Entry& station =
        from.timetable.stations()[static_cast<size_t>(line(from, r.times[0].lines[0]).station)];
    return {{"id", station.id},         {"when", when_names[static_cast<size_t>(r.when)]},
            {"start", r.start},         {"stop", r.stop},
            {"kind", s.kind},           {"name", s.name},
            {"iso", country.iso},       {"country", s.itu.empty() ? "" : country.name},
            {"text", s.text},           {"best", r.best},
            {"freqs", std::move(freqs)}};
}

std::vector<Row> plan(const Sources& from, bool guide, const std::string& kind) {
    std::vector<Row> rows;
    Planner planner(from, rows);
    const auto& all = from.timetable.specials();
    for (size_t i = 0; i < all.size(); ++i)
        if (kind.empty() || all[i].kind == kind) planner.add(i, guide);
    // Within a kind, those that are always on are on now too, so they come before what is still to start.
    const auto place = [&](When w) {
        if (guide) return static_cast<int>(w);
        return w == When::on ? 0 : w == When::all_day ? 1 : w == When::next ? 2 : 3;
    };
    std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
        const auto key = [&](const Row& r) {
            return std::pair(place(r.when), r.when == When::on ? r.stop : r.start);
        };
        return key(a) < key(b);
    });
    return rows;
}

json kind_list(const Sources& from) {
    json out = json::array();
    const std::vector<Row> rows = plan(from, false, "");
    for (const char* kind : kinds) {
        int stations = 0, on = 0;
        for (const Row& r : rows) {
            if (from.timetable.specials()[r.station].kind != kind) continue;
            ++stations;
            on += r.when == When::on || r.when == When::all_day;
        }
        if (stations) out.push_back({{"kind", kind}, {"stations", stations}, {"on", on}});
    }
    return out;
}
}  // namespace

json special_list(const json& args, const Sources& from) {
    const std::string kind = args.value("kind", "");
    const bool by_kind = args.value("view", "guide") == "kinds";
    if (by_kind && kind.empty()) return {{"kinds", kind_list(from)}};
    json rows = json::array();
    for (const Row& r : plan(from, !by_kind, kind)) rows.push_back(row_json(r, from));
    return {{"stations", std::move(rows)}};
}
}  // namespace ox::stations
