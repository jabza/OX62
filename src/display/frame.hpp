#pragma once
// The window of an app: its header line, column headings, the box for a list, a map or a graph, and the
// status.
#include <string>
#include <vector>

#include "draw.hpp"

namespace ox {
struct FrameLook {
    std::string title, part, right;  // "BROADCASTS", "Global", "00:14 UTC". The title gets capitals by itself
    std::string warning;             // before right: "Last season's times"
    struct Heading {
        std::string text;
        int x = 0;
        Side side = Side::left;
        bool operator==(const Heading&) const = default;
    };
    std::vector<Heading> headings;
    int progress = -1;          // thousandths, in place of the headings
    std::string status, count;  // "20m, voice" and "1 of 7"
    Colour status_colour = Colour::text_dim;
    bool two_lines = false;  // the list box is 205 high then, for rows of 29
    std::string second, second_right;
    bool operator==(const FrameLook&) const = default;
};

class AppFrame : public Drawn<FrameLook> {
public:
    explicit AppFrame(lv_obj_t* parent);
    void show(FrameLook next);  // only the lines that changed
};
// Inside its frame, where a list, a map or a graph goes: seven rows, and as far from the window's left as
// from its right.
constexpr Box app_box(bool two_lines = false) {
    return {16, 173, 768, two_lines ? 7 * 29 : 7 * 30};
}
}  // namespace ox
