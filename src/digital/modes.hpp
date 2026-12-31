#pragma once
// What there is to know about a mode. The part of the service that has the mode writes it down (part.hpp).
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/loop.hpp"
#include "reader.hpp"
#include "sender.hpp"
#include "turn_clock.hpp"

namespace ox::digital {
// "8/250" of Olivia, "fast" of JS8. A mode without kinds has one, and it has no name.
struct Kind {
    std::string name;
    float width_hz = 0;   // of a signal, from its mark up
    double turn_s = 0;    // 0: it has no turns
    double starts_s = 0;  // so far into its turn a message begins
    double late_s = 0;    // up to here into the turn it still goes out, without the part that has passed
};

struct Place {
    std::string band;  // "20m"
    int64_t hz;        // the dial
    bool operator==(const Place&) const = default;
};

// Whose radio it is, from the settings. Each is empty until the person has typed it.
struct Me {
    std::string call;  // with the ending: "Q0ABC/P"
    std::string grid;
    std::string name;
    bool operator==(const Me&) const = default;
};

// What a reader and a sender begin with.
struct Start {
    Loop& loop;
    const Clock& clock;
    std::string kind;
    Me me;
    float mark_hz;
    bool lsb;     // the sound is upside down
    Finds finds;  // for the reader
};

struct Mode {
    std::string name;             // "ft8", as in every Look and Listen
    std::string label;            // "FT8", for a person
    std::vector<Kind> kinds{{}};  // the first is the one it opens with
    bool for_a_person = true;     // false: only another service opens it, for something of its own

    float mark_hz = 1500;  // where the mark is at first. 0: it has none, and the big knob tunes the radio
    int low_hz = 100, high_hz = 3200;  // the radio's filter
    int64_t lsb_below_hz = 0;          // LSB-D below this frequency, USB-D above it
    double watts = 5;                  // at first
    bool own_watts = false;            // its power is kept apart from the other modes'
    bool needs_grid = false;           // what it sends has your grid square in it

    // Its usual frequencies in this ITU region (1 to 3), lowest first, one for each band.
    std::function<std::vector<Place>(const std::string& kind, int region)> places;
    std::function<std::unique_ptr<Reader>(const Start&)> reader;
    std::function<std::unique_ptr<Sender>(const Start&)> sender;  // none: it only receives

    const Kind* kind(const std::string& wanted) const;
};

// In places: the one for the band we're on, or else for the other band, or 20m's, or the first.
size_t nearest_place(const std::vector<Place>& places, const std::string& band, const std::string& else_band);
}  // namespace ox::digital
