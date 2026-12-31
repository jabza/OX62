#pragma once
#include <cstdint>
#include <vector>

#include <lvgl.h>
#include "gl.hpp"

namespace ox {
// LVGL's part of the picture: one see-through layer of 800 x 480 that lies over the signals.
class Ui {
public:
    Ui();
    ~Ui();
    bool refresh();  // draws what changed, in memory. False when nothing did
    void upload();   // sends only that to the graphics chip. Before any drawing, as the driver waits for the
                     // chip here
    void draw(const Place& place) const;

private:
    static void flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels);

    lv_display_t* display_;
    lv_draw_buf_t* picture_;
    std::vector<lv_area_t> changed_;
    struct Program {
        GLuint id;
        GLint place;
    };
    Program smooth_, hard_;
    GLuint texture_, buffer_;
};
}  // namespace ox
