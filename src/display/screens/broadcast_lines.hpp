#pragma once
// What Broadcasts makes of Stations' answers: each row, and everything the rest of the screen says while it's
// the chosen one.
#include <cstdint>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "../list.hpp"
#include "../services.hpp"

namespace ox::broadcasts {
enum class Level {
    local,
    stations,     // of the world, A to Z, or those that were found
    countries,    // that have some
    country,      // the stations of one
    frequencies,  // of one station
    special,      // what is on, and what's next
    kinds,        // of special stations
    kind,         // the stations of one
    aircraft
};

struct Dial {
    int64_t hz = 0;
    std::string mode;
    bool operator==(const Dial&) const = default;
};

// What a press opens. Nothing: it tunes there.
struct Inside {
    enum class What { nothing, country, kind, station } what = What::nothing;
    std::string id, name;  // as Stations calls it, and the words for it
    std::string says;      // on the button, under Open
};

struct Line {
    std::string key;  // the same from one answer to the next. A heading has none
    std::string id;   // of the station
    Row row;
    std::string status, second;  // the two lines under the list
    bool heard = false;          // the second one says what you hear there
    bool by_clock = false;       // the second one says whether it's on now, and when it is next
    std::string name;            // for Memories
    std::vector<Dial> dials;     // its frequencies now, or the next one
    int dial = 0;                // which one the row shows
    Inside inside;
    const json* from = nullptr;  // the station in Stations' answer, which has to stay as long as this does
};
using Lines = std::vector<Line>;

std::vector<Column> columns(Level level);
constexpr bool two_lines(Level level) {
    return level != Level::local && level != Level::countries && level != Level::kinds &&
           level != Level::aircraft;
}

// What each is made of is in docs/services.md, under Stations. now is the time of day in UTC.
Lines local_lines(const json& stations);
Lines country_lines(const json& countries);
Lines frequency_lines(const json& station, std::time_t now);
Lines special_lines(const json& stations, Level level, std::time_t now);
Lines kind_lines(const json& kinds);
Lines aircraft_lines(const json& families);

// Around you, by their hertz: how strong each should be, 1 to 4.
using Bars = std::map<int64_t, int>;
// These can be thousands, so each has only what finds it again, and no words. with_dial() makes the rest for
// the few that are looked at.
Lines station_lines(const json& stations);
// The same station with another of its frequencies in the row, or with its best one for -1.
Line with_dial(const Line& line, int dial, Level level, std::time_t now, const Bars& bars);

std::string dial_words(int64_t hz);        // "15410 kHz", "106.8 MHz"
std::string strength_words(int bars);      // "Strong."
std::string kind_words(std::string kind);  // "Number stations"
bool same_place(int64_t hz, int64_t radio_hz);
}  // namespace ox::broadcasts
