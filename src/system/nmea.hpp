#pragma once
// What a GPS receiver says: one line of text (NMEA 0183) for each kind of fact, once a second or so.
#include <ctime>
#include <optional>
#include <string>

#include "common/geo.hpp"

namespace ox::system {
struct Fix {
    std::optional<Position> at;  // nothing while it doesn't know
    int satellites = 0;
    std::optional<double>
        time;  // UTC, seconds since 1970, of the line read last. Only from a line that has the date
};

class Nmea {
public:
    // Takes whatever has arrived, and says whether at least one whole line was right.
    bool take(const std::string& bytes);
    const Fix& fix() const { return fix_; }
    // The time in the line that came last, once.
    std::optional<double> new_time();

private:
    bool line(const std::string& text);
    std::string left_;
    Fix fix_;
    std::optional<double> new_time_;
};
}  // namespace ox::system
