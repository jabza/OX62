#pragma once
// Something that may be worth hearing now.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/geo.hpp"

namespace ox::online::explore {
struct Idea {
    std::string id;  // the same from one day to the next
    std::string
        kind;  // "station", "mystery", "air_sea", "time", "digital", "morse", "voice" (hams) or "local"
    std::string name;   // "Radio Romania Int."
    std::string hears;  // what one hears, a few words: "In English, for Europe"
    std::string text;   // a sentence about it, from the lists. May be empty
    std::string iso, country, mode;
    std::string app, page;  // the app that reads it, and the Field guide's page about it. Mostly empty
    double until = 0;       // UTC, 0 when that isn't known
    int bars = 0;           // 1 to 4, 0 when nobody can say
    int unusual = 0;        // the more, the rarer. It decides between two with as many bars
    bool long_shot = false;

    // Where it can be tuned to now; the one that comes in best is chosen. hz is that one.
    std::vector<int64_t> choices;
    int64_t hz = 0;

    // Where it comes from, or may come from, and with how much power. Empty: not known.
    std::vector<Position> from;
    double kilowatts = 0;
};
using Ideas = std::vector<Idea>;

// What the radio can be tuned to, whatever a list says.
bool can_receive(int64_t hz);
}  // namespace ox::online::explore
