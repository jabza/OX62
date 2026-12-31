#include "ui.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "moment.hpp"
#include "plates.hpp"
#include "theme.hpp"

namespace ox {
static constexpr int width = 800, height = 480;

Ui::Ui() {
    lv_init();
    lv_tick_set_cb(now_ms);
    display_ = lv_display_create(width, height);
    lv_display_set_user_data(display_, this);
    // Premultiplied, because see-through things on top of each other only come out right that way.
    constexpr auto format = LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED;
    lv_display_set_color_format(display_, format);
    picture_ = lv_draw_buf_create(width, height, format, width * 4);
    lv_display_set_draw_buffers(display_, picture_, nullptr);
    lv_display_set_render_mode(display_, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display_, flush);
    // LVGL's own timer would draw whenever it likes. Display decides when a picture is made.
    lv_display_delete_refr_timer(display_);

    if (!strstr(reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS)), "GL_EXT_unpack_subimage")) {
        fprintf(stderr, "This graphics driver can't take part of a picture\n");
        exit(1);
    }
    constexpr char vertex[] = R"(
        attribute vec4 spot;
        uniform mat3 place;
        varying vec2 at;
        void main() {
            gl_Position = vec4((place * vec3(spot.xy, 1.0)).xy, 0.0, 1.0);
            at = spot.zw;
        })";
    // LVGL keeps blue first and OpenGL ES 2 reads red first.
    smooth_.id = make_program("ui", vertex, R"(
        precision mediump float;
        uniform sampler2D picture;
        varying vec2 at;
        void main() { gl_FragColor = texture2D(picture, at).bgra; })",
                              {"spot"});
    // LVGL smooths every edge with greys, and 1-bit has none. Here each pixel becomes ink or paper.
    hard_.id = make_program("ui in ink", vertex, R"(
        precision mediump float;
        uniform sampler2D picture;
        uniform vec4 paper;
        varying vec2 at;
        void main() {
            vec4 pixel = texture2D(picture, at);
            gl_FragColor = vec4(paper.rgb * step(0.45, pixel.g), step(0.5, pixel.a));
        })",
                            {"spot"});
    glUseProgram(hard_.id);
    glUniform4fv(glGetUniformLocation(hard_.id, "paper"), 1, to_gl(paper).data());
    for (auto* program : {&smooth_, &hard_}) program->place = glGetUniformLocation(program->id, "place");
    texture_ = make_texture(GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    constexpr float corners[] = {0, 0, 0, 0, width, 0, 1, 0, 0, height, 0, 1, width, height, 1, 1};
    glGenBuffers(1, &buffer_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof corners, corners, GL_STATIC_DRAW);
}

Ui::~Ui() {
    lv_display_delete(display_);
    lv_draw_buf_destroy(picture_);
    forget_plates();
    lv_deinit();
}

void Ui::flush(lv_display_t* display, const lv_area_t* area, uint8_t*) {
    static_cast<Ui*>(lv_display_get_user_data(display))->changed_.push_back(*area);
    lv_display_flush_ready(display);
}

bool Ui::refresh() {
    lv_timer_handler();
    lv_display_refr_timer(nullptr);
    return !changed_.empty();
}

void Ui::upload() {
    if (changed_.empty()) return;
    glBindTexture(GL_TEXTURE_2D, texture_);
    glPixelStorei(GL_UNPACK_ROW_LENGTH_EXT, width);
    for (const auto& a : changed_)
        glTexSubImage2D(GL_TEXTURE_2D, 0, a.x1, a.y1, lv_area_get_width(&a), lv_area_get_height(&a), GL_RGBA,
                        GL_UNSIGNED_BYTE, picture_->data + (a.y1 * width + a.x1) * 4);
    glPixelStorei(GL_UNPACK_ROW_LENGTH_EXT, 0);
    changed_.clear();
}

void Ui::draw(const Place& place) const {
    const Program& program = theme().one_bit ? hard_ : smooth_;
    glUseProgram(program.id);
    glUniformMatrix3fv(program.place, 1, GL_FALSE, place.data());
    glBindTexture(GL_TEXTURE_2D, texture_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    glEnableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
}  // namespace ox
