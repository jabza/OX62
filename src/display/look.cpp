#include "look.hpp"

namespace ox {
Colour on(Is is, Colour usual) {
    switch (is) {
        case Is::plain:
            return usual;
        case Is::chosen:
            return Colour::sel_text;
        case Is::changing:
            return theme().one_bit ? usual : Colour::sel_text;  // 1-bit goes back to paper
        case Is::blocked:
            return Colour::btn_off_text;
    }
    return usual;
}

void ground(Canvas& canvas, Box box, Is is, int corner) {
    const Theme& t = theme();
    if (is == Is::changing) {
        canvas.fill(box, t.one_bit ? Colour::row : Colour::sel_bg, corner);
        canvas.frame(box, Colour::edited, t.edit_border, corner);
    } else if (is == Is::chosen) {
        canvas.fill(box, Colour::sel_bg, corner);
        canvas.frame(box, Colour::sel_border, t.chosen_border, corner);
    } else {
        canvas.fill(box, Colour::row, corner);
        canvas.frame(box, is == Is::blocked ? Colour::btn_off_border : Colour::row_border, 1, corner);
    }
}
}  // namespace ox
