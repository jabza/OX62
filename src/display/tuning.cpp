#include "tuning.hpp"

#include <algorithm>
#include <cmath>

#include "common/bands.hpp"
#include "signals.hpp"
#include "words.hpp"

namespace ox {
using enum Colour;

ScaleLook scale_of(const View& view, Box box) {
    ScaleLook look;
    if (!view.sane()) return look;
    const double step = grid_step(view.span_hz);
    const int digits = step >= 1000 ? 3 : step >= 100 ? 4 : 5;
    const double left = std::max(view.centre_hz - view.span_hz / 2, 0.);
    for (double hz = std::ceil(left / step) * step; hz <= view.centre_hz + view.span_hz / 2; hz += step) {
        const int x = int(std::floor(view.x_of(hz, box)));
        std::string text = number(hz / 1e6, digits);
        // One that would be cut off at the side is left out.
        const int half = width_of(text, Role::text) / 2 + 2;
        if (x - half >= box.x && x + half <= box.x + box.w) look.numbers.push_back({x, std::move(text)});
    }
    return look;
}

void draw_scale(Canvas& c, const ScaleLook& look) {
    const float middle = float(c.box.y) + float(c.box.h) / 2;
    for (const auto& one : look.numbers)
        if (!look.small || (one.x >= 100 && one.x <= 700))
            c.words(one.text, look.small ? Role::scale : Role::text, look.small ? text_dim : text,
                    float(one.x), middle, {Side::middle});
}

StripLook strip_of(const View& view, Box box, int region) {
    using enum StripLook::Part::Use;
    StripLook look;
    if (!view.sane()) return look;
    for (const auto& part : ham_plan(region)) {
        const auto x_of = [&](int64_t hz) {
            return int(
                std::lround(std::clamp(view.x_of(double(hz), box), double(box.x), double(box.x + box.w))));
        };
        const int from = x_of(part.from_hz), to = x_of(part.to_hz);
        if (to <= from) continue;
        const auto use = part.use == Use::cw        ? morse
                         : part.use == Use::digital ? digital
                         : part.use == Use::beacon  ? beacon
                                                    : voice;
        // Two of the same next to each other are one.
        if (!look.parts.empty() && look.parts.back().use == use && look.parts.back().to == from)
            look.parts.back().to = to;
        else
            look.parts.push_back({from, to, use});
    }
    return look;
}

void draw_strip(Canvas& c, const StripLook& look) {
    using enum StripLook::Part::Use;
    for (const auto& part : look.parts) {
        const Box box{part.from, c.box.y, part.to - part.from, c.box.h};
        const auto [with, name] = part.use == morse     ? std::pair(bp_cw, tr("CW"))
                                  : part.use == digital ? std::pair(bp_dig, tr("DIG"))
                                  : part.use == voice   ? std::pair(bp_ssb, tr("SSB"))
                                                        : std::pair(bp_bcn, std::string());
        const bool one_bit = theme().one_bit;
        c.fill(box, with, 0, look.see_through && !one_bit ? 80 : 100);
        if (one_bit && part.use != beacon) c.frame(box, text);
        if (width_of(name, Role::strip, 1) + 8 <= box.w)
            c.words(name, Role::strip, bp_text, float(box.x) + float(box.w) / 2, float(box.y) + 9,
                    {Side::middle, 0, 1});
    }
}

Box knob_box(const KnobLook& look, int y) {
    return {6, y, 42 + width_of(look.name + " ", Role::text) + width_of(look.value, Role::text) + 10, 30};
}

void draw_knob_ground(Canvas& c) {
    const int corner = theme().button_corner;
    c.fill(c.box, dialog, corner, theme().knob_box_opacity);
    if (theme().one_bit) c.frame(c.box, control_border, 1, corner);
}

void draw_knob(Canvas& c, const KnobLook& look) {
    draw_knob_ground(c);
    const int x = c.box.x + 21, y = c.box.y + 15;  // the middle of the icon
    // All of them an even number wide, so that their middles are the same.
    c.arc(x, y, 10, 2, 0, 360, text_mute);
    if (look.two_rings)
        c.fill({x - 4, y - 4, 8, 8}, accent, LV_RADIUS_CIRCLE);
    else
        c.fill({x - 1, y - 7, 2, 7}, accent);
    const float middle = float(y);
    c.words(look.name, Role::text, text_dim, 48, middle);
    c.words(look.value, Role::text, text_value, float(48 + width_of(look.name + " ", Role::text)), middle);
}
}  // namespace ox
