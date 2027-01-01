#pragma once
// What the screen does while nobody touches the radio: the Matrix rain, less light, and dark. You go on
// hearing everything.
#include <cstdint>
#include <optional>

#include "gl.hpp"
#include "keys.hpp"
#include "rain.hpp"

namespace ox {
// A touch that only ended something, like the rain or what the web page sends. The rest of the same press or
// turn then does nothing more.
class RestOfTouch {
public:
    void begin(const Press& press);
    void begin(const Turn& turn);
    bool takes(const Press& press);
    bool takes(const Turn& turn);

private:
    std::optional<Key> key_;    // still down
    std::optional<Knob> knob_;  // still turning, as a turn has no end of its own
    uint32_t since_ = 0;
};

class LeftAlone {
public:
    struct Wishes {
        int rain_min = 0, dim_min = 0, dark_min = 0;  // after so many minutes; 0 is never
        int slow = 1;                                 // the rain: 1 normal, 2 slow, 3 very slow
        int light = 70, dim_to = 20;                  // of the screen, in percent
    };
    enum class Shows { screen, rain, dark };

    // On to now. busy: something is going on that has to be seen, so it ends, and time begins again after it.
    // True when the picture has to be made again.
    bool tick(const Wishes& wishes, bool busy);
    // At once, and until somebody is at the radio or something goes wrong.
    void darken() { darkened_ = true; }
    bool darkened() const { return darkened_; }
    Shows shows() const { return shows_; }
    int light() const { return light_; }  // what the lamps should give now
    void paint_rain(const Place& place) { rain_.draw(place); }

    // Somebody is at the radio. The first touch only brings the screen back, also one that is only dimmed:
    // then this is true, and so it is for the rest of the same press or turn.
    bool wakes(const Press& press, bool stops = false);  // stops: a button that stops what is being sent
    bool wakes(const Turn& turn);
    bool wakes(bool at_radio);  // a letter
    void wake();                // without a touch, for something that has gone wrong
    uint32_t untouched_ms() const;

private:
    // The web page doesn't know that the screen is dimmed, and sees what it presses.
    bool asleep(bool at_radio) const { return darkened_ || shows_ != Shows::screen || (dimmed_ && at_radio); }
    void show_the_screen();

    Shows shows_ = Shows::screen;
    int light_ = -1;
    bool dimmed_ = false, darkened_ = false, was_busy_ = false;
    uint32_t touched_;
    RestOfTouch waker_;
    FullRain rain_;

public:
    LeftAlone();
};
}  // namespace ox
