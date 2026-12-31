#pragma once
// The frequency bar. Everything on it has its middle at y 91, and where one side has two lines the pair has.
#include <string>
#include <vector>

#include "draw.hpp"

namespace ox {
struct BarLook {
    std::string name;    // of the band or the station you're tuned to, never of an app
    std::string detail;  // what a station is: "Aviation weather", or who has the radio: "Phone is in control"
    enum class Left { band, station, sending } left = Left::band;
    std::string dial;     // "14.074.000"
    int step_digit = -1;  // the one the big knob turns, counted from the right
    bool locked = false;
    std::string mode, call, grid;
    struct Small {
        std::string text;
        enum class Is { off, on, red, warning, recording } is = Is::off;
        bool operator==(const Small&) const = default;
    };
    // From right to left, above the callsign: DNF, NB, NR, XIT, RIT, SPL, RX, and a red dot while it records.
    std::vector<Small> small;
    // Beside the band's name while Morse is read: its speed, and 15 bars that say how to tune to it.
    struct Morse {
        int wpm = 0;  // 0 is nobody
        bool bars = false;
        int lit = -1;     // 0 to 14, 7 is right on it
        int light = 100;  // percent: it goes out slowly
        bool operator==(const Morse&) const = default;
    } morse;
    bool operator==(const BarLook&) const = default;
};

class FrequencyBar : public Drawn<BarLook> {
public:
    explicit FrequencyBar(lv_obj_t* parent);
    void show(BarLook next);  // turning the big knob only draws the digits that change
};
// The digit a step changes, for step_digit: 1000 Hz is the fifth from the right, as the point counts too.
int digit_of(double step_hz);
}  // namespace ox
