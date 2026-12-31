#include "rows.hpp"

#include <algorithm>
#include <cmath>

namespace ox {
using enum Colour;

static void draw_switch(Canvas& c, int right, int middle, bool on_now, Is is) {
    const Box box{right - 54, middle - 13, 54, 26};
    const Box knob{box.x + (on_now ? 32 : 4), box.y + 4, 18, 18};
    if (theme().one_bit && is == Is::chosen) {  // on a row of ink: paper, and the knob in ink when it's on
        c.fill(box, on_now ? sel_text : sel_bg, 14);
        c.frame(box, sel_text, 2, 14);
        c.fill(knob, on_now ? sel_bg : sel_text, 10);
        return;
    }
    c.fill(box, on_now ? switch_on : switch_bg, 14);
    c.frame(box, is == Is::plain ? control_border : on(is, control_border), 2, 14);
    c.fill(knob, on_now ? switch_on_knob : switch_off, 10);
}

static void draw_slider(Canvas& c, int x, int middle, const SettingLook& look) {
    const bool one_bit = theme().one_bit, inked = one_bit && look.is == Is::chosen;
    const Box bar{x, middle - 5, 112, 10};
    const Colour line = inked ? sel_text : track_line;
    c.fill(bar, inked ? sel_bg : track, 5);
    c.frame(bar, line, 1, 5);
    // At both ends the knob is still on the bar.
    const auto place = [](int thousandths) { return int(std::lround(10 + float(thousandths) * .092f)); };
    const int at = place(std::clamp(look.slider, 0, 1000)), start = look.middle < 0 ? 0 : place(look.middle);
    if (look.middle >= 0) c.fill({x + start - 1, middle - 9, 2, 18}, line);
    const int from = std::min(at, start);
    c.fill({x + from, middle - 5, std::max(1, std::abs(at - start)), 10}, inked ? sel_text : fill, 5);
    const int knob_x = x + at;
    if (!one_bit && look.is != Is::plain)
        c.fill({knob_x - 12, middle - 12, 24, 24}, look.is == Is::changing ? edited : sel_border, 12);
    c.fill({knob_x - 10, middle - 10, 20, 20}, one_bit ? (inked ? sel_bg : row) : knob, 10);
    if (one_bit) c.frame({knob_x - 10, middle - 10, 20, 20}, inked ? sel_text : knob, 3, 10);
}

// Drawn, not a letter, so that it looks the same in every font.
static void draw_arrow(Canvas& c, int x, int middle, bool to_right, Colour with) {
    for (int row = 0; row < 12; ++row) {
        const int w = std::min(11, 2 * std::min(row, 11 - row) + 1);
        c.fill({to_right ? x : x + 11 - w, middle - 6 + row, w, 1}, with);
    }
}

void draw_setting(Canvas& c, const SettingLook& look) {
    using enum SettingLook::Control;
    ground(c, c.box, look.is, theme().row_corner);
    const int middle = c.box.y + c.box.h / 2, left = c.box.x + 16;
    int right = c.box.x + c.box.w - 16;
    if (look.opens) {
        c.icon(Icon::arrow, on(look.is, text_mute), float(right), float(middle), Side::right);
        right -= width_of(Icon::arrow) + 12;
    }
    const bool usable = look.is != Is::blocked;
    if (usable && look.control == on_off) {
        draw_switch(c, right, middle, look.on, look.is);
        right -= 63;
    }
    const bool arrows = (look.control == choices || look.control == swatch) &&
                        (look.is == Is::chosen || look.is == Is::changing);
    const Colour arrow = look.is == Is::changing ? edited : theme().one_bit ? sel_text : sel_border;
    if (arrows) {
        draw_arrow(c, right - 11, middle, true, arrow);
        right -= 20;
    }
    // The name and the value share what's left. When both are too long, each gets half of it.
    const int patch = usable && look.control == swatch ? 56 : 0;
    const int room = right - left - 8 - (arrows ? 20 : 0) - patch, name = width_of(look.name, Role::text);
    const int most = std::max(room - name, room / 2);
    const int spacing = spacing_to_fit(look.value, Role::text, most);
    int value = std::min(width_of(look.value, Role::text, spacing), most), last = right - value;
    if (arrows) draw_arrow(c, last - 20, middle, false, arrow);
    if (usable && look.control == slider) {
        value = std::max({value, look.room, 58});
        last = right - value - 9 - 112;
        draw_slider(c, last, middle, look);
    }
    if (arrows) last -= 20;
    if (patch) {
        const Box box{last - patch, middle - 12, 46, 24};
        if (look.own_swatch == ox::none)
            c.fill(box, look.swatch, 5);
        else
            c.fill(box, look.own_swatch, 5);
        c.frame(box, on(look.is, text), 1, 5);
        last -= patch;
    }
    c.words(look.value, Role::text,
            on(look.is, look.quiet               ? text_mute
                        : look.control == slider ? text_value
                                                 : text_soft),
            float(right), float(middle), {Side::right, value, spacing});
    const int name_room = last - 8 - left;
    const int wide = c.words(look.name, Role::text, on(look.is, text), float(left), float(middle),
                             {Side::left, name_room, spacing_to_fit(look.name, Role::text, name_room)});
    if (look.news) c.dot(float(left + wide + 13), float(middle), 4, on(look.is, info));
    if (!usable) c.pale(c.box);
}

void draw_heading(Canvas& c, const HeadingLook& look) {
    const float middle = float(c.box.y) + 12;
    c.icon(look.icon, accent, float(c.box.x), middle, Side::left);
    const int w =
        c.words(look.text, Role::small, text_dim, float(c.box.x) + 26, middle, {Side::left, c.box.w - 60});
    c.fill({c.box.x + 26 + w + 8, c.box.y + 12, c.box.w - 26 - w - 8, 1}, dialog_border);
}

void draw_tile(Canvas& c, const TileLook& look) {
    ground(c, c.box, look.is, theme().row_corner);
    const float x = float(c.box.x), y = float(c.box.y), h = float(c.box.h);
    if (look.centred) {
        c.words(look.name, look.role, on(look.is, text), x + float(c.box.w) / 2, y + h / 2,
                {Side::middle, c.box.w - 8});
    } else {
        const int left = look.icon == Icon::none ? 16 : 49;
        c.icon(look.icon, on(look.is, accent), x + 27, y + h / 2);
        const int room = c.box.w - left - 6;
        const bool one = look.line.empty();
        // The pair of lines stands around the middle of the tile, a little above it.
        c.words(look.name, look.role, on(look.is, text), x + float(left), one ? y + h / 2 : y + h / 2 - 11.5f,
                {Side::left, room});
        c.words(look.line, Role::note, on(look.is, text_dim), x + float(left), y + h / 2 + 13,
                {Side::left, room});
    }
    if (look.news) c.dot(x + float(c.box.w) - 14, y + 14, 5, on(look.is, info));
    if (look.is == Is::blocked) c.pale(c.box);
}

void draw_path(Canvas& c, const PathLook& look) {
    // From the left edge of the rows below it to their right edge.
    constexpr int left = 12, right = 788, arrow = 34, apart = 20;
    const auto wide = [](const std::string& level) {
        return level.empty() ? 0 : width_of(level, Role::text) + arrow;
    };
    int room =
        right - left - wide(look.parent) - wide(look.between) - width_of(look.name, Role::text) - apart;
    // Of three levels the first one goes when the help would be cut.
    const bool all = look.between.empty() || width_of(look.help, Role::small) <= room;
    if (!all) room += wide(look.parent);
    float x = left;
    for (const std::string& level : {all ? look.parent : "", look.between}) {
        if (level.empty()) continue;
        x += float(c.words(level, Role::text, text_mute, x, 87));
        c.icon(Icon::arrow, text_mute, x + arrow / 2, 87);
        x += arrow;
    }
    c.words(look.name, Role::text, text_value, x, 87);
    c.words(look.help, Role::small, text_dim, right, 87, {Side::right, room});
}
}  // namespace ox
