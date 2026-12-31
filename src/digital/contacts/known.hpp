#pragma once
// What the lists and the Logbook know of a callsign.
#include <string>

namespace ox::digital::contacts {
struct Known {
    // From Stations.
    std::string country, flag, continent;  // empty when it isn't known
    double lat = 0, lon = 0;               // of the country's middle
    // From the Logbook, about this band and mode.
    bool contacted = false;
    bool contacted_today = false;
    bool new_country = false;  // nobody there was ever contacted
};

// Where we are, as far as a CQ for certain people asks for it.
struct Home {
    std::string continent;  // "EU"
    std::string prefix;     // "DL"
};

// Whether we're one of those that a CQ is for. only_to is the word after CQ, or empty. Contests aren't for
// us, as they want other messages; nor is a word that nobody knows.
bool is_for_us(const std::string& only_to, const std::string& their_continent, const Home& home);
}  // namespace ox::digital::contacts
