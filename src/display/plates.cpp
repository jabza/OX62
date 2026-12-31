#include "plates.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "theme.hpp"

namespace ox {
namespace {
struct Look {
    Colour top = Colour::bg, bottom = Colour::bg, frame = Colour::bg;
    int corner = 0;
    bool scan = false, glint = false, pale = false;  // pale: every second dot of the frame is left out
};

Look look_of(Plate plate) {
    const Theme& t = theme();
    using enum Colour;
    switch (plate) {
        case Plate::panel:
            return {bar, bar_grad, bar_border, t.panel_corner, true, t.glint};
        case Plate::panel_sending:
            return {bar, bar_grad, err, t.panel_corner, true, t.glint};
        case Plate::bar:
            return {bar, bar_grad, strip_border, t.panel_corner, true, t.glint};
        case Plate::window:
            return {dialog, dialog_grad, strip_border, t.panel_corner, true, t.glint};
        case Plate::tag:
            return {pill_off, pill_off, pill_border, t.tag_corner};
        case Plate::tag_on:
            return {pill_on, pill_on, pill_border, t.tag_corner};
        case Plate::mode:
            return {mode_bg, mode_bg, mode_border, t.tag_corner};
        case Plate::button:
            return {btn, btn_grad, btn_border, t.button_corner, true};
        case Plate::button_on:
            return {sel_bg, sel_grad, sel_border, t.button_corner};
        case Plate::button_off:
            return {btn_grad, btn_grad, btn_off_border, t.button_corner, false, false, t.one_bit};
        case Plate::button_red:
            return {tx_bg, tx_bg, tx_bg, t.button_corner};
    }
    return {};
}

struct Mixed {
    float r = 0, g = 0, b = 0;
};

Mixed parts(Rgb c) {
    return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255)};
}
Mixed mix(Mixed a, Mixed b, float share) {
    return {a.r + (b.r - a.r) * share, a.g + (b.g - a.g) * share, a.b + (b.b - a.b) * share};
}

// How much of this pixel lies inside a box with round corners.
float inside(int x, int y, int w, int h, float inset, float corner) {
    const float cx = std::abs(float(x) + .5f - float(w) / 2) - (float(w) / 2 - inset - corner);
    const float cy = std::abs(float(y) + .5f - float(h) / 2) - (float(h) / 2 - inset - corner);
    const float away = cx > 0 && cy > 0 ? std::hypot(cx, cy) : std::max(cx, cy);
    return std::clamp(corner + .5f - away, 0.f, 1.f);
}

lv_draw_buf_t* draw_plate(Plate plate, int w, int h) {
    auto* picture = lv_draw_buf_create(uint32_t(w), uint32_t(h), LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED, 0);
    const Look look = look_of(plate);
    const Rgb top = colour(look.top), bottom = colour(look.bottom), frame = colour(look.frame),
              lit = colour(Colour::glint);
    const int rim = look.corner + 2;  // further in, each line has one colour
    for (int y = 0; y < h; ++y) {
        auto* out = reinterpret_cast<lv_color32_t*>(lv_draw_buf_goto_xy(picture, 0, uint32_t(y)));
        const float down = h > 1 ? float(y) / float(h - 1) : 0;
        Mixed ground = theme().fade ? mix(parts(top), parts(bottom), down) : parts(top);
        if (look.scan && y % 2 && theme().scan_lines)
            ground = mix(ground, {}, float(theme().scan_lines) / 100);
        for (int x = 0; x < w; ++x) {
            const float outer = inside(x, y, w, h, 0, float(look.corner));
            const bool framed = frame != none && !(look.pale && (x + y) % 2);
            const float inner = framed ? inside(x, y, w, h, 1, float(std::max(look.corner - 1, 0))) : outer;
            float cover = top == none ? 0 : inner;
            Mixed c = ground;
            if (framed && outer > 0) {
                const float edge = outer - inner;
                c = cover + edge > 0 ? mix(c, parts(frame), edge / (cover + edge)) : c;
                cover += edge;
            }
            if (look.glint && lit != none) {
                const float along = float(w) * .4f;
                if (y == 0 && x >= 3 && float(x) < along)
                    c = mix(c, parts(lit), .78f * (1 - float(x) / along));
                if (x == 0 && y >= 3 && y < 14) c = mix(c, parts(lit), .5f * (1 - float(y) / 14));
            }
            const auto byte = [&](float v) { return uint8_t(v * cover + .5f); };
            out[x] = lv_color32_make(byte(c.r), byte(c.g), byte(c.b), uint8_t(cover * 255 + .5f));
            if (x == rim && y >= rim && y < h - rim)
                for (; x + 1 < w - rim; ++x) out[x + 1] = out[x];
        }
    }
    lv_draw_buf_set_flag(picture, LV_IMAGE_FLAGS_PREMULTIPLIED);
    return picture;
}

std::map<std::tuple<Plate, int, int>, lv_draw_buf_t*> kept;
}  // namespace

const lv_draw_buf_t* plate_picture(Plate plate, int w, int h) {
    auto& picture = kept[{plate, w, h}];
    if (!picture) picture = draw_plate(plate, w, h);
    return picture;
}

void forget_plates() {
    for (auto& [key, picture] : kept) lv_draw_buf_destroy(picture);
    kept.clear();
}
}  // namespace ox
