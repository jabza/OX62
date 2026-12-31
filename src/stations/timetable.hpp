#pragma once
// What stations.db holds, apart from the local transmitters and the callsigns: who is on which frequency and
// when, aircraft, and calling frequencies. In memory, because every name on the screen comes from here.
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "calendar.hpp"
#include "common/geo.hpp"
#include "database.hpp"
#include "entry.hpp"

namespace ox::stations {
// A frequency at a time of the day.
struct Line {
    int64_t hz = 0;
    Hours hours;
    bool sure = true;     // false: no fixed times
    bool behind = false;  // named only when nothing else fits, like a jammer
    bool digital = false;
    std::string kind, mode;  // the kind as in names.hpp
    std::string slots;       // the minutes past the hour at which a weather broadcast begins, "05 35"
    std::string language, target, site;  // codes. site is empty for the own country
    int station = 0, special = -1;       // indexes
    std::optional<Position> to, from;    // the middle of the area it is for, and the sender's country
    double km_to = unknown_km, km_from = unknown_km;  // see set_place()
    bool on = false;                                  // now: see set_time()
};

// A station of Broadcasts > Special.
struct Special {
    std::string kind, name, itu, text;  // kind: "numbers", "military", "marker", "jammer", "time" or "other"
    std::vector<Time> times;
};

// Aircraft frequencies that belong together. areas is like "europe americas".
struct Family {
    std::string code, area, name, kind, areas;
    std::vector<int64_t> hz;
};

struct Mark {
    int64_t hz = 0;
    std::string name, kind, regions;  // "123": the ITU regions it is used in
};

struct Country {
    std::string iso, name;
};

class Timetable {
public:
    Timetable() = default;
    explicit Timetable(const Database& db);

    void set_place(std::optional<Position> place);
    void set_time(const Calendar& now);

    const std::vector<Line>& lines() const { return lines_; }             // lowest frequency first
    std::span<const Line> between(int64_t from_hz, int64_t to_hz) const;  // both ends count
    const std::vector<Entry>& stations() const { return stations_; }      // A to Z
    const std::vector<Special>& specials() const { return specials_; }
    const std::vector<Family>& families() const { return families_; }
    const std::vector<Mark>& marks() const { return marks_; }  // the more important first

    Country country(const std::string& itu) const;
    std::string language(const std::string& codes) const;  // "Hindi and English"
    std::string place(const std::string& code) const;      // as it follows "to" or "from": "the Far East"
    // The codes of the language that somebody asks for by its name, or the beginning of it, or its code.
    std::set<std::string> language_codes(const std::string& asked) const;

    time_t season_end() const { return season_end_; }
    // The start of a line's time that is on after a moment, or of the next one. 0 when none is known.
    time_t start(const Line& line, const Calendar& now, time_t after) const;

private:
    void read_words(const Database& db);
    void read_others(const Database& db);
    void read_lines(const Database& db);
    void make_stations(const std::vector<std::pair<std::string, std::string>>& names);
    std::vector<Time> times_of(const std::vector<int>& lines) const;
    bool goes_on(const std::vector<int>& before, const std::vector<int>& after) const;

    std::vector<Line> lines_;
    std::vector<Entry> stations_;
    std::vector<Special> specials_;
    std::vector<Family> families_;
    std::vector<Mark> marks_;
    std::map<std::string, Country> countries_;
    std::map<std::string, std::string> languages_, areas_;
    time_t season_end_ = 0;
};

// "E,S" to its codes.
std::vector<std::string> split(const std::string& codes);
// "a, b and c", each only once.
std::string sentence_list(const std::vector<std::string>& words);
}  // namespace ox::stations
