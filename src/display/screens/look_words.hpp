#pragma once
// What the rows of Settings say about something a service knows: the network's name, how old the backup is.
#include <ctime>
#include <string>

#include "../services.hpp"

namespace ox {
struct Words {
    std::string text;
    bool quiet = false;  // Off or None
    bool operator==(const Words&) const = default;
};
// Its service hasn't said yet, or isn't there.
inline Words not_known() {
    return {};
}

// setting is the name of the row in data/settings.json, look what its service says. The settings are asked
// only for the units.
Words look_words(const std::string& setting, const json& look, const Services& services);

std::string ago(std::time_t time);                                    // "3 days ago"
std::string bytes_words(double bytes);                                // "24 GB", "64 MB"
std::string percent_words(const std::string& what, const json& job);  // "Downloading 42%"
}  // namespace ox
