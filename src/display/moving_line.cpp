#include "moving_line.hpp"

#include <algorithm>

#include "moment.hpp"

namespace ox {
constexpr int gap = 60;          // from its end to where it begins again
constexpr int stands_ms = 2500;  // first, so that its beginning can be read
constexpr int ms_a_dot = 25;

static void draw(Canvas& c, const MovingLook& look) {
    const float left = float(c.box.x - look.gone), middle = float(c.box.y + 10);
    const int width = c.words(look.text, Role::small, look.with, left, middle);
    if (look.gone) c.words(look.text, Role::small, look.with, left + float(width + gap), middle);
}

MovingLine::MovingLine(lv_obj_t* parent, Box box) : Drawn(parent, box, draw) {}

void MovingLine::show(const std::string& text, Colour with) {
    if (text != shown().text) {
        width_ = width_of(text, Role::small);
        since_ = now_ms();
    }
    int gone = 0;
    if (width_ > box().w) {
        const int all = width_ + gap, round = stands_ms + all * ms_a_dot;
        gone = std::max(int((now_ms() - since_) % uint32_t(round)) - stands_ms, 0) / ms_a_dot;
    }
    shown_at_ = now_ms();
    Drawn::show({text, with, gone});
}

bool MovingLine::moves() const {
    return width_ > box().w && now_ms() - shown_at_ >= uint32_t(ms_a_dot);
}
}  // namespace ox
