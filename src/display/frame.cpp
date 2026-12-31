#include "frame.hpp"

#include <algorithm>

#include "words.hpp"

namespace ox {
using enum Colour;

static void draw_frame(Canvas& c, const FrameLook& look) {
    c.plate(c.box, Plate::window);
    const std::string title = capitals(look.title);
    const int title_end = 20 + c.words(title, Role::list, text_head, 20, 138);
    int right = c.words(look.right, Role::list, text_head, 780, 138, {Side::right, 300});
    if (!look.warning.empty())
        right += 20 + c.words(look.warning, Role::list, warn, float(760 - right), 138, {Side::right, 300});
    const int part = std::max(150, title_end + 20);
    if (!look.part.empty())
        c.words(look.part, Role::list, accent, float(part), 138, {Side::left, 760 - right - part});

    if (look.progress >= 0) {
        c.fill({15, 162, 770, 4}, track, 2);
        c.fill({15, 162, 770 * std::min(look.progress, 1000) / 1000, 4}, fill, 2);
    } else {
        for (const auto& heading : look.headings)
            c.words(heading.text, Role::small, text_dim, float(heading.x), 161, {heading.side});
    }

    const Box inside = app_box(look.two_lines);
    const Box around{inside.x - 1, inside.y - 1, inside.w + 2, inside.h + 2};
    c.fill(around, panel);
    c.frame(around, list_border);

    const auto line = [&](const std::string& left, const std::string& at_right, float middle, Colour with) {
        const int taken = c.words(at_right, Role::small, text_dim, 780, middle, {Side::right, 380});
        if (!left.empty()) c.words(left, Role::small, with, 20, middle, {Side::left, 740 - taken});
    };
    // One line or two in the middle of what's left under the box.
    line(look.status, look.count, look.two_lines ? 390.5f : 404.5f, look.status_colour);
    if (look.two_lines) line(look.second, look.second_right, 412, text_dim);
}

AppFrame::AppFrame(lv_obj_t* parent) : Drawn(parent, {2, 118, 796, 308}, draw_frame) {}

void AppFrame::show(FrameLook next) {
    FrameLook& now = change();
    if (next == now) return;
    const FrameLook was = std::exchange(now, std::move(next));
    if (was.two_lines != now.two_lines) return redraw();
    if (was.title != now.title || was.part != now.part || was.right != now.right ||
        was.warning != now.warning)
        redraw({12, 124, 776, 30});
    if (was.headings != now.headings || was.progress != now.progress) redraw({12, 154, 776, 17});
    if (was.status != now.status || was.status_colour != now.status_colour || was.count != now.count)
        redraw({12, now.two_lines ? 380 : 394, 776, 20});
    if (was.second != now.second || was.second_right != now.second_right) redraw({12, 402, 776, 21});
}
}  // namespace ox
