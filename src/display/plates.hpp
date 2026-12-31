#pragma once
// The grounds of panels, tags and buttons, drawn once for each size and kept. A panel with a fade, round
// corners, a frame, scan lines and a lit edge then costs no more than copying a picture. Only for things of a
// fixed size: every size is one more picture kept.
#include <lvgl.h>

namespace ox {
enum class Plate {
    panel,
    panel_sending,
    bar,
    window,
    tag,
    tag_on,
    mode,
    button,
    button_on,
    button_off,
    button_red
};

// The picture of it in the theme that's on.
const lv_draw_buf_t* plate_picture(Plate plate, int w, int h);
void forget_plates();  // the theme changed
}  // namespace ox
