#pragma once
// Text that grows at its end, like a page: Morse, RTTY, PSK and Olivia. It fills its box from the top. Once
// that is full the newest line is at the bottom, and the others glide up for it.
#include <string>
#include <vector>

#include "draw.hpp"
#include "glide.hpp"

namespace ox {
struct TextPiece {
    int x = 0;  // from where the line begins
    std::string text;
    Colour with = Colour::text;  // text_mute: not sure yet
    bool operator==(const TextPiece&) const = default;
};
using TextLine = std::vector<TextPiece>;

class GrowingText {
public:
    GrowingText(lv_obj_t* parent, Box box, int line_high, Role role);
    void show(std::vector<TextLine> lines);  // all of them, already broken to the width of the box
    void place(Box box) { shown_.place(box); }
    void hide(bool hidden) { shown_.hide(hidden); }

private:
    struct Look {
        std::vector<TextLine> lines;
        int top = 0, line_high = 0;  // top: where the first one begins, from the top of the box
        Role role = Role::text;
        bool operator==(const Look&) const = default;
    };
    int lines_further(const std::vector<TextLine>& now) const;
    void draw();
    static void draw_text(Canvas& canvas, const Look& look);

    const int line_high_, lines_seen_;
    const Role role_;
    std::vector<TextLine> lines_;
    Glide glide_;
    int way_ = 0;  // what is gliding, from its beginning
    Drawn<Look> shown_;
};
}  // namespace ox
