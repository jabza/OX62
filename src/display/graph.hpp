#pragma once
// A chart in the box of an app: SWR over a band, the forecast over a day, the air pressure over a week.
#include <string>
#include <vector>

#include "draw.hpp"

namespace ox {
struct GraphLook {
    // Every place is a part of the plot: 0 at its left or its foot, 1 at its right or its top.
    struct Label {
        float at = 0;
        std::string text;
        bool line = true;
        bool operator==(const Label&) const = default;
    };
    std::vector<Label> across, up;
    struct Zone {
        float from = 0, to = 0;
        Colour colour = Colour::ok;
        int percent = 15;
        bool operator==(const Zone&) const = default;
    };
    std::vector<Zone> zones;
    struct Curve {
        std::vector<float> heights;   // evenly from left to right; below 0 there is a gap
        std::vector<Colour> colours;  // one for all of it, or one for each height
        bool behind = false;          // one to compare with
        bool operator==(const Curve&) const = default;
    };
    std::vector<Curve> curves;
    float marker = -1, tuned = -1;
    bool operator==(const GraphLook&) const = default;
};
constexpr Box plot_box{64, 180, 712, 181};
constexpr Box graph_box{16, 173, 768, 210};
void draw_graph(Canvas& canvas, const GraphLook& look);  // a Drawn with graph_box
}  // namespace ox
