#include "find.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>

#include "number.hpp"
#include "text.hpp"

namespace ox::stations {
namespace {
constexpr size_t most_rows = 200;

// What is asked, checked and ready to compare with.
struct Question {
    std::vector<std::string> words;
    std::string text;
    int64_t near_hz = 0;  // the text was a frequency
    std::set<std::string> kinds;
    std::string country;
    std::optional<std::set<std::string>> languages;  // codes
    int64_t from_hz = 0, to_hz = std::numeric_limits<int64_t>::max();
    bool only_on = false, for_here = false, only_timetable = false;
    std::string order = "best";
    size_t skip = 0, max = 50;
    Calendar at;
};

// "5505", "5505 kHz", "5.505" and "93.5 MHz". 0 for anything else.
int64_t frequency_in(const std::string& text) {
    char* rest = nullptr;
    const double n = std::strtod(text.c_str(), &rest);
    std::string unit = plain(rest);
    std::erase(unit, ' ');
    if (rest == text.c_str() || !std::isfinite(n) || (!unit.empty() && unit != "khz" && unit != "mhz"))
        return 0;
    // Shortwave stations are listed in kHz, and nobody writes MHz without a point above 136.
    const bool khz = unit == "khz" || (unit.empty() && text.find('.') == std::string::npos && n > 136);
    const double hz = n * (khz ? 1e3 : 1e6);
    return hz >= 1e5 && hz <= 1.4e8 ? std::llround(hz) : 0;
}

Question question(const json& args, const Sources& from) {
    Question q;
    q.text = args.value("text", "");
    q.near_hz = frequency_in(q.text);
    std::istringstream words(plain(q.text));
    for (std::string w; words >> w;) q.words.push_back(w);
    if (args.contains("kinds")) q.kinds = args["kinds"].get<std::set<std::string>>();
    q.country = args.value("country", "");
    if (const std::string l = args.value("language", ""); !l.empty())
        q.languages = from.timetable.language_codes(l);
    q.from_hz = whole(args, "from", q.from_hz);
    q.to_hz = whole(args, "to", q.to_hz);
    q.for_here = args.value("for_here", false);
    q.order = args.value("order", q.order);
    q.skip = count(args, "skip", 0, 1'000'000);
    q.max = count(args, "max", q.max, most_rows);
    q.at = from.now;
    const json on = args.value("on", json("any"));
    if (on.is_number()) q.at.set(static_cast<time_t>(std::clamp<int64_t>(whole(on), 0, 4'000'000'000)));
    q.only_on = on != "any";
    return q;
}

bool is_from(const Entry& e, const std::string& country) {
    if (e.itu == country || (!e.iso.empty() && e.iso == country)) return true;
    const std::string wanted = plain(country);
    return !e.country.empty() && (plain(e.country) == wanted || (e.iso == "GB" && wanted == "uk"));
}

bool speaks(const Time& t, const std::set<std::string>& languages, const Timetable& timetable) {
    return std::any_of(t.lines.begin(), t.lines.end(), [&](int i) {
        const auto codes = split(timetable.lines()[static_cast<size_t>(i)].language);
        return std::any_of(codes.begin(), codes.end(),
                           [&](const auto& code) { return languages.contains(code); });
    });
}

bool has_words(const Entry& e, const std::vector<std::string>& words) {
    return std::all_of(words.begin(), words.end(),
                       [&](const std::string& w) { return e.search.find(w) != std::string::npos; });
}

// An entry with those of its times that fit.
struct Found {
    const Entry* entry;
    std::vector<const Time*> times, on;
    double km = unknown_km;
    time_t next = 0;
    int match = 2;  // 0: the name is just what was typed, 1: it begins with it
};

const Time* nearest(const std::vector<const Time*>& times) {
    return *std::min_element(times.begin(), times.end(),
                             [](const Time* a, const Time* b) { return a->km < b->km; });
}

std::vector<Found> search(const Question& q, const Sources& from) {
    std::vector<Found> out;
    const std::string typed = plain(q.text);
    const auto look_at = [&](const Entry& e) {
        if ((!q.kinds.empty() && !q.kinds.contains(e.kind)) || (!q.country.empty() && !is_from(e, q.country)))
            return;
        const bool by_name = has_words(e, q.words);
        if (!by_name && !q.near_hz) return;
        Found f{&e, {}, {}, unknown_km, 0, e.sort == typed ? 0 : e.sort.starts_with(typed) ? 1 : 2};
        const int64_t reach = q.near_hz >= 30'000'000 ? 50'000 : 1000;
        for (const Time& t : e.times) {
            if (t.hz < q.from_hz || t.hz > q.to_hz || (q.for_here && !t.for_here())) continue;
            if (!by_name && std::abs(t.hz - q.near_hz) > reach) continue;
            if (q.languages && !speaks(t, *q.languages, from.timetable)) continue;
            const bool on = is_on(t, from, q.at);
            if (q.only_on && !on) continue;
            f.times.push_back(&t);
            if (on) f.on.push_back(&t);
        }
        if (f.times.empty()) return;
        f.km = nearest(f.on.empty() ? f.times : f.on)->km;
        out.push_back(std::move(f));
    };
    if (!q.only_timetable)
        for (const Entry& e : from.others) look_at(e);
    for (const Entry& e : from.timetable.stations()) look_at(e);
    return out;
}

void sort_by(const std::string& order, std::vector<Found>& found, const Sources& from, const Calendar& at) {
    const auto by = [&](auto key) {
        std::sort(found.begin(), found.end(), [&](const Found& a, const Found& b) {
            const auto x = key(a), y = key(b);
            return x != y ? x < y
                          : std::tie(a.entry->sort, a.entry->id) < std::tie(b.entry->sort, b.entry->id);
        });
    };
    if (order == "next") {
        for (Found& f : found)
            for (const Time* t : f.times)
                if (const time_t s = next_start(*t, from, at); s && (!f.next || s < f.next)) f.next = s;
        by([](const Found& f) { return std::pair(!f.next, f.next); });
    } else if (order == "frequency") {
        by([](const Found& f) { return f.times[0]->hz; });
    } else if (order == "name") {
        by([](const Found&) { return 0; });
    } else {
        by([](const Found& f) { return std::tuple(f.match, f.on.empty(), f.km); });
    }
}

// The frequencies a row shows: those on now, or else the one that is on next.
json row(const Found& f, const Sources& from, const Calendar& at) {
    const Entry& e = *f.entry;
    std::vector<const Time*> shown = f.on;
    time_t next = 0;
    const Time* first = nullptr;
    for (const Time* t : f.times)
        if (const time_t s = next_start(*t, from, at); s && (!next || s < next)) next = s, first = t;
    if (shown.empty()) shown = {first ? first : f.times[0]};
    // Two languages can share a frequency at different hours.
    shown.erase(
        std::unique(shown.begin(), shown.end(), [](const Time* a, const Time* b) { return a->hz == b->hz; }),
        shown.end());
    json freqs = json::array();
    for (const Time* t : shown) freqs.push_back(time_json(*t, from, at));
    const Time* best = nearest(shown);
    return {{"id", e.id},
            {"kind", e.kind},
            {"name", e.name},
            {"itu", e.itu},
            {"iso", e.iso},
            {"country", e.country},
            {"on", f.on.empty() ? 0 : static_cast<int>(shown.size())},
            {"times", f.times.size()},
            {"next", next ? json(next) : json()},
            {"best", std::find(shown.begin(), shown.end(), best) - shown.begin()},
            {"freqs", std::move(freqs)}};
}

json rows(const std::vector<Found>& found, const Question& q, const Sources& from) {
    json out = json::array();
    for (size_t i = q.skip; i < found.size() && out.size() < q.max; ++i)
        out.push_back(row(found[i], from, q.at));
    return out;
}

// Broadcasts' filter: "mw" is medium wave and "sw" all above it.
void add_part(json& question, const std::string& part) {
    if (part == "mw") question["from"] = 525'000, question["to"] = 1'705'000;
    if (part == "sw") question["from"] = 1'705'001, question["to"] = 30'000'000;
}

Question timetable_question(json asked, const json& args, const Sources& from) {
    if (args.value("on_air", false)) asked["on"] = "now";
    add_part(asked, args.value("part", "all"));
    Question q = question(asked, from);
    q.only_timetable = true;
    return q;
}

const Entry* entry_of(const json& args, const Sources& from) {
    const std::string id = args.value("id", ""), name = plain(args.value("name", ""));
    const Entry* begins = nullptr;
    for (const auto* list : {&from.timetable.stations(), &from.others})
        for (const Entry& e : *list) {
            if (id.empty() ? !name.empty() && e.sort == name : e.id == id) return &e;
            if (!begins && !name.empty() && e.sort.starts_with(name)) begins = &e;
        }
    return begins;
}
}  // namespace

bool is_on(const Time& t, const Sources& from, const Calendar& at) {
    if (!t.sure) return false;
    if (t.part_day) return sun_up(t.transmitter, at.now()) == (t.part_day == 'D');
    const auto on = [&](int i) { return at.on(from.timetable.lines()[static_cast<size_t>(i)].hours); };
    return t.lines.empty() || std::any_of(t.lines.begin(), t.lines.end(), on);
}

time_t next_start(const Time& t, const Sources& from, const Calendar& at) {
    const auto line = [&](int i) -> const Line& { return from.timetable.lines()[static_cast<size_t>(i)]; };
    if (std::any_of(t.lines.begin(), t.lines.end(), [&](int i) { return line(i).hours == Hours{}; }))
        return 0;
    // What goes on at midnight, or with another of its lines, doesn't start again there: only after a break.
    for (time_t now = at.now();;) {
        time_t next = 0, until = 0;
        for (int i : t.lines) {
            const time_t s = from.timetable.start(line(i), at, now);
            if (s && s <= now) until = std::max(until, s + line(i).hours.minutes() * 60);
            if (s > now && (!next || s < next)) next = s;
        }
        if (!until) return next;
        now = until;
    }
}

json time_json(const Time& t, const Sources& from, const Calendar& at) {
    const bool on = is_on(t, from, at);
    const time_t next = on ? 0 : next_start(t, from, at);
    json out{{"hz", t.hz}, {"mode", t.mode}, {"on", on}, {"next", next ? json(next) : json()}};
    if (t.lines.empty()) return out;
    // Two programmes can share the hours and differ in the days: while one is on, only that one counts.
    const Timetable& table = from.timetable;
    std::string languages, slots, site;
    std::vector<std::string> targets;
    std::map<int, int> weekdays;  // by which of the month they are
    bool digital = true;
    for (int i : t.lines) {
        const Line& l = table.lines()[static_cast<size_t>(i)];
        if (on && !at.on(l.hours)) continue;
        weekdays[l.hours.nth] |= l.hours.days;
        digital &= l.digital;
        languages += (languages.empty() || l.language.empty() ? "" : ",") + l.language;
        targets.push_back(table.place(l.target));
        slots = l.slots;
        site = l.site;
    }
    std::string days;
    for (const auto& [nth, mask] : weekdays)
        days += (days.empty() ? "" : ", ") + days_text({.days = mask, .nth = nth});
    out["digital"] = digital;
    out["sure"] = t.sure;
    out["start"] = t.hours.start;
    out["stop"] = t.hours.stop ? t.hours.stop : 1440;
    out["days"] = days;
    out["lang"] = table.language(languages);
    out["target"] = sentence_list(targets);
    out["site"] = table.place(site);
    out["site_iso"] = site.empty() ? "" : table.country(site).iso;
    out["slots"] = slots;
    return out;
}

json find(const json& args, const Sources& from) {
    const Question q = question(args, from);
    std::vector<Found> found = search(q, from);
    sort_by(q.order, found, from, q.at);
    return {{"total", found.size()}, {"rows", rows(found, q, from)}};
}

json global_list(const json& args, const Sources& from) {
    const Question q = timetable_question({{"text", args.value("search", "")},
                                           {"country", args.value("country", "")},
                                           {"skip", whole(args, "from", 0)},
                                           {"max", whole(args, "max", 50)}},
                                          args, from);
    std::vector<Found> found = search(q, from);
    // Within a country those on the air come first. Everywhere else it is A to Z, as the timetable is
    // already.
    if (!q.country.empty())
        std::stable_partition(found.begin(), found.end(), [](const Found& f) { return !f.on.empty(); });
    return {{"total", found.size()}, {"from", q.skip}, {"stations", rows(found, q, from)}};
}

json country_list(const json& args, const Sources& from) {
    struct Count {
        std::string itu, iso;
        int stations = 0, on = 0;
    };
    std::map<std::pair<std::string, std::string>, Count> countries;  // by name
    int stations = 0;
    for (const Found& f : search(timetable_question(json::object(), args, from), from)) {
        Count& c = countries[{plain(f.entry->country), f.entry->country}];
        c.itu = f.entry->itu;
        c.iso = f.entry->iso;
        ++c.stations;
        c.on += !f.on.empty();
        ++stations;
    }
    json list = json::array();
    for (const auto& [name, c] : countries)
        list.push_back(
            {{"itu", c.itu}, {"iso", c.iso}, {"name", name.second}, {"stations", c.stations}, {"on", c.on}});
    return {{"stations", stations}, {"countries", std::move(list)}};
}

json one_station(const json& args, const Sources& from) {
    const Entry* e = entry_of(args, from);
    if (!e) return nullptr;
    json asked{{"on", args.value("on", json("any"))}};
    add_part(asked, args.value("part", "all"));
    const Question q = question(asked, from);
    struct Row {
        const Time* time;
        bool on;
        time_t next;
    };
    std::vector<Row> all;
    for (const Time& t : e->times)
        if (t.hz >= q.from_hz && t.hz <= q.to_hz)
            if (const bool on = is_on(t, from, q.at); on || !q.only_on)
                all.push_back({&t, on, next_start(t, from, q.at)});
    // On the air first, by frequency, then the others by when they start. Those that never do come last.
    std::stable_sort(all.begin(), all.end(), [](const Row& a, const Row& b) {
        const auto key = [](const Row& r) { return std::tuple(!r.on, !r.on && !r.next, r.on ? 0 : r.next); };
        return key(a) < key(b);
    });
    json freqs = json::array();
    int best = 0;
    for (size_t i = 0; i < all.size(); ++i) {
        freqs.push_back(time_json(*all[i].time, from, q.at));
        const Row& b = all[static_cast<size_t>(best)];
        if (all[i].on == b.on && all[i].on && all[i].time->km < b.time->km) best = static_cast<int>(i);
    }
    return {{"id", e->id},     {"kind", e->kind}, {"name", e->name},
            {"itu", e->itu},   {"iso", e->iso},   {"country", e->country},
            {"text", e->text}, {"best", best},    {"freqs", std::move(freqs)}};
}
}  // namespace ox::stations
