#include "timetable.hpp"

#include <algorithm>
#include <sstream>

#include "text.hpp"

namespace ox::stations {
namespace {
std::optional<Position> position(const Query& q, int column) {
    if (q.empty(column)) return {};
    return Position{q.real(column), q.real(column + 1)};
}

Line read_line(const Query& q) {
    Line l;
    l.hz = q.number(0);
    const auto n = [&](int column) { return static_cast<int>(q.number(column)); };
    l.hours = {n(1), n(2), n(3), n(4), n(5), n(6), n(7)};
    if (l.hours.start == l.hours.stop) l.hours.start = l.hours.stop = 0;  // all day has no beginning
    l.sure = q.number(8);
    l.behind = q.number(9);
    l.kind = q.text(10) == "time" ? "special" : q.text(10);
    l.mode = plain(q.text(11));
    if ((l.digital = l.mode == "drm")) l.mode = "am";
    if (!q.empty(12)) l.special = n(12) - 1;
    l.slots = q.text(13);
    l.language = q.text(14);
    l.target = q.text(15);
    l.site = q.text(16);
    l.to = position(q, 17);
    l.from = position(q, 19);
    return l;
}
}  // namespace

Timetable::Timetable(const Database& db) {
    read_words(db);
    read_others(db);
    read_lines(db);
    Query q(db, "SELECT value FROM info WHERE key = 'schedule'");
    if (q.next()) season_end_ = stations::season_end(q.text(0));
}

void Timetable::read_words(const Database& db) {
    Query q(db, "SELECT type, code, iso, name FROM word");
    while (q.next()) {
        const std::string type = q.text(0);
        if (type == "country")
            countries_[q.text(1)] = {q.text(2), q.text(3)};
        else
            (type == "language" ? languages_ : areas_)[q.text(1)] = q.text(3);
    }
}

void Timetable::read_others(const Database& db) {
    Query special(db, "SELECT kind, name, itu, text FROM special ORDER BY id");
    while (special.next())
        specials_.push_back({special.text(0), special.text(1), special.text(2), special.text(3), {}});
    Query family(db, "SELECT code, area, name, kind, areas FROM family ORDER BY id");
    while (family.next())
        families_.push_back(
            {family.text(0), family.text(1), family.text(2), family.text(3), family.text(4), {}});
    Query aero(db, "SELECT family, hz FROM aero ORDER BY family, hz");
    while (aero.next()) families_.at(static_cast<size_t>(aero.number(0) - 1)).hz.push_back(aero.number(1));
    Query mark(db, "SELECT hz, name, kind, regions FROM mark ORDER BY rank");
    while (mark.next()) marks_.push_back({mark.number(0), mark.text(1), mark.text(2), mark.text(3)});
}

void Timetable::read_lines(const Database& db) {
    // The radio doesn't go below 100 kHz.
    Query q(
        db,
        "SELECT hz, start, stop, days, nth, first, last, season, sure, behind, kind, mode, special, slots, "
        "lang, target, site, lat, lon, from_lat, from_lon, name, itu FROM schedule WHERE hz >= 100000 "
        "ORDER BY hz, start, stop, first");
    std::map<std::pair<std::string, std::string>, int> known;
    std::vector<std::pair<std::string, std::string>> names;
    while (q.next()) {
        Line l = read_line(q);
        const auto [it, added] = known.try_emplace({q.text(21), q.text(22)}, static_cast<int>(names.size()));
        if (added) names.push_back(it->first);
        l.station = it->second;
        lines_.push_back(std::move(l));
    }
    make_stations(names);
}

void Timetable::make_stations(const std::vector<std::pair<std::string, std::string>>& names) {
    std::vector<std::vector<int>> lines(names.size()), special_lines(specials_.size());
    for (size_t i = 0; i < lines_.size(); ++i) {
        const Line& l = lines_[i];
        lines[static_cast<size_t>(l.station)].push_back(static_cast<int>(i));
        if (l.special >= 0) special_lines.at(static_cast<size_t>(l.special)).push_back(static_cast<int>(i));
    }
    for (size_t i = 0; i < names.size(); ++i) {
        const auto& [name, itu] = names[i];
        const Line& first = lines_[static_cast<size_t>(lines[i][0])];
        const Country c = country(itu);
        Entry e{name + "/" + itu, first.kind, name,        itu, c.iso,
                c.name,           "",         plain(name), "",  times_of(lines[i])};
        if (first.special >= 0) e.text = specials_[static_cast<size_t>(first.special)].text;
        e.search = e.sort + " " + plain(c.name) + " " + plain(e.text);
        stations_.push_back(std::move(e));
    }
    std::sort(stations_.begin(), stations_.end(),
              [](const Entry& a, const Entry& b) { return std::tie(a.sort, a.id) < std::tie(b.sort, b.id); });
    for (size_t i = 0; i < stations_.size(); ++i)
        for (const Time& t : stations_[i].times)
            for (int line : t.lines) lines_[static_cast<size_t>(line)].station = static_cast<int>(i);
    for (size_t i = 0; i < specials_.size(); ++i) specials_[i].times = times_of(special_lines[i]);
}

// The hours after midnight go on where the ones before it stop, with the same programme from the same place.
bool Timetable::goes_on(const std::vector<int>& before, const std::vector<int>& after) const {
    return std::equal(before.begin(), before.end(), after.begin(), after.end(), [&](int x, int y) {
        const Line &a = lines_[static_cast<size_t>(x)], &b = lines_[static_cast<size_t>(y)];
        Hours same = a.hours;
        same.start = b.hours.start;
        same.stop = b.hours.stop;
        return a.hz == b.hz && a.hours.stop == b.hours.start && same == b.hours && a.sure == b.sure &&
               a.digital == b.digital && a.language == b.language && a.target == b.target && a.site == b.site;
    });
}

// One for all the lines of a frequency at the same hours, and one for hours in a row with the same programme.
std::vector<Time> Timetable::times_of(const std::vector<int>& lines) const {
    std::vector<Time> out;
    std::vector<int> before;
    for (size_t i = 0, end = 0; i < lines.size(); i = end) {
        const Line& l = lines_[static_cast<size_t>(lines[i])];
        std::vector<int> group;
        for (end = i; end < lines.size(); ++end) {
            const Line& x = lines_[static_cast<size_t>(lines[end])];
            if (x.hz != l.hz || x.hours.start != l.hours.start || x.hours.stop != l.hours.stop) break;
            group.push_back(lines[end]);
        }
        if (!before.empty() && goes_on(before, group)) {
            Time& t = out.back();
            t.hours.stop = l.hours.stop;
            if (t.hours.stop == t.hours.start) t.hours.start = t.hours.stop = 0;
            t.lines.insert(t.lines.end(), group.begin(), group.end());
        } else {
            out.push_back({l.hz, l.mode, l.digital, l.sure, l.hours, group, 0, {}, unknown_km});
        }
        before = std::move(group);
    }
    return out;
}

void Timetable::set_place(std::optional<Position> place) {
    for (Line& l : lines_) {
        l.km_to = place && l.to ? km_between(*place, *l.to) : unknown_km;
        l.km_from = place && l.from ? km_between(*place, *l.from) : unknown_km;
    }
    for (Entry& e : stations_)
        for (Time& t : e.times) {
            t.km = unknown_km;
            for (int line : t.lines) t.km = std::min(t.km, lines_[static_cast<size_t>(line)].km_to);
        }
}

void Timetable::set_time(const Calendar& now) {
    for (Line& l : lines_) l.on = now.on(l.hours);
}

std::span<const Line> Timetable::between(int64_t from_hz, int64_t to_hz) const {
    const auto from = std::lower_bound(lines_.begin(), lines_.end(), from_hz,
                                       [](const Line& l, int64_t hz) { return l.hz < hz; });
    const auto to =
        std::upper_bound(from, lines_.end(), to_hz, [](int64_t hz, const Line& l) { return hz < l.hz; });
    return {from, to};
}

time_t Timetable::start(const Line& line, const Calendar& now, time_t after) const {
    if (!line.sure) return 0;
    // The world's timetable is for one season. What we keep by hand is for every year.
    const bool one_season = !line.behind && season_end_ > now.now();
    return now.start(line.hours, after, one_season ? season_end_ : now.now() + 368 * 86400);
}

Country Timetable::country(const std::string& itu) const {
    const auto it = countries_.find(itu);
    return it == countries_.end() ? Country{"", itu} : it->second;
}

std::string Timetable::language(const std::string& codes) const {
    std::vector<std::string> words;
    for (const auto& code : split(codes)) {
        const auto it = languages_.find(code);
        words.push_back(it == languages_.end() ? code : it->second);
    }
    return sentence_list(words);
}

std::set<std::string> Timetable::language_codes(const std::string& asked) const {
    std::set<std::string> out;
    const std::string wanted = plain(asked);
    for (const auto& [code, name] : languages_)
        if (code == asked || (wanted.size() >= 3 && plain(name).starts_with(wanted))) out.insert(code);
    return out;
}

std::string Timetable::place(const std::string& code) const {
    const auto it = areas_.find(code);
    return it != areas_.end() ? it->second : code.empty() ? code : country(code).name;
}

std::vector<std::string> split(const std::string& codes) {
    std::vector<std::string> out;
    std::istringstream in(codes);
    for (std::string code; std::getline(in, code, ',');) out.push_back(code);
    return out;
}

std::string sentence_list(const std::vector<std::string>& words) {
    std::vector<std::string> once;
    for (const auto& w : words)
        if (!w.empty() && std::find(once.begin(), once.end(), w) == once.end()) once.push_back(w);
    std::string out;
    for (size_t i = 0; i < once.size(); ++i)
        out += (i == 0 ? "" : i + 1 == once.size() ? " and " : ", ") + once[i];
    return out;
}
}  // namespace ox::stations
