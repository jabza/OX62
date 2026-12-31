#pragma once
// The aircraft that were heard on HFDL and what they said, out of dumphfdl's lines of JSON.
//
// What counts as a report, and as a position that an aircraft gave of itself, is OpenX6X00's src/hfdl.c
// (LGPL-2.1-or-later). A place that it plans to be at never counts.
#include <deque>
#include <optional>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "common/geo.hpp"

namespace ox::digital {
class AircraftHeard {
public:
    // One line, heard at this time. Whether it was a signal at all.
    bool hear(const std::string& line, double time);

    json aircraft(double time, const std::optional<Position>& here) const;  // the latest first
    json messages() const;                                                  // newest first
    size_t said() const { return said_; }  // how many messages there have been

private:
    struct Aircraft {
        std::string icao, flight, registration;
        std::optional<Position> place;
        double time = 0;
        std::string text;  // of its last message, on one line
        int count = 0;     // of its messages
    };
    struct Message {
        std::string flight, registration;
        double time;
        std::string text;
    };
    Aircraft* find(const std::string& icao, const std::string& flight, const std::string& registration,
                   double time);
    static void positions(const json& acars, std::optional<Position>& place);

    std::vector<Aircraft> aircraft_;
    std::deque<Message> messages_;  // oldest first
    size_t said_ = 0;
};
}  // namespace ox::digital
