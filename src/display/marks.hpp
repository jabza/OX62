#pragma once
// Names on the picture of the signals: who is between these frequencies, as Stations says. Two lines of small
// words, each beside the line at its own frequency.
#include <string>
#include <vector>

#include "draw.hpp"
#include "known.hpp"

namespace ox {
// The red line, from its first dot to the one after its last. Nothing is drawn over it.
struct RedLine {
    int from = 0, to = 0;
};

struct MarksLook {
    struct Mark {
        int x = 0;           // of its line
        int words = 0;       // where the ground of its words begins
        int row = 0;         // of the two
        bool left = false;   // the words are left of the line
        bool tuned = false;  // you're tuned to it: the red line is its line
        std::string text;
        Colour with = Colour::text;
        bool operator==(const Mark&) const = default;
    };
    std::vector<Mark> marks;
    bool operator==(const MarksLook&) const = default;
};
// names is what Stations answered. here is what already has its name in the frequency bar, or null. Nothing
// is right of the last one.
MarksLook marks_of(const json& names, const json& here, const View& view, double tuned_hz, int right, RedLine red);
void draw_marks(Canvas& canvas, const MarksLook& look);

class Marks {
public:
    Marks(Services& services, const Known& known, lv_obj_t* parent, const std::function<void()>& changed);
    // Before every picture, at y and not further than right.
    void show(const View& view, double tuned_hz, int y, int right, RedLine red);
    void redraw() { shown_.redraw(); }

private:
    json kinds() const;

    Services& services_;
    const Known& known_;
    Look names_;
    Drawn<MarksLook> shown_;
    uint32_t asked_ms_ = 0;
    json memories_;  // those it was asked with
};
}  // namespace ox
