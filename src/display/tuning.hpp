#pragma once
// What belongs to the picture of the signals: the numbers under it, the band's parts, and the two knob lines.
#include <string>
#include <vector>

#include "draw.hpp"
#include "view.hpp"

namespace ox {
struct ScaleLook {
    struct Number {
        int x = 0;
        std::string text;
        bool operator==(const Number&) const = default;
    };
    std::vector<Number> numbers;
    bool small = false;  // at the front of the 3D picture
    bool operator==(const ScaleLook&) const = default;
};
ScaleLook scale_of(const View& view, Box box);
void draw_scale(Canvas& canvas, const ScaleLook& look);

struct StripLook {
    struct Part {
        int from = 0, to = 0;  // dots of the screen
        enum class Use { morse, digital, voice, beacon } use = Use::voice;
        bool operator==(const Part&) const = default;
    };
    std::vector<Part> parts;
    bool see_through = false;  // over the 3D picture
    bool operator==(const StripLook&) const = default;
};
StripLook strip_of(const View& view, Box box, int region);  // the ham plan of that part of the world
void draw_strip(Canvas& canvas, const StripLook& look);

struct KnobLook {
    std::string name, value;  // "Volume", "30"
    bool two_rings = false;   // the double knob, or the volume knob
    bool operator==(const KnobLook&) const = default;
};
Box knob_box(const KnobLook& look, int y);  // as wide as its words
void draw_knob(Canvas& canvas, const KnobLook& look);
void draw_knob_ground(Canvas& canvas);  // what is behind them, and behind whatever else lies on the signals
}  // namespace ox
