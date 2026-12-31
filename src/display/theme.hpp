#pragma once
// A theme gives colours, letters, edges and the way signals are drawn. Never sizes, places or words.
#include <array>
#include <cstdint>
#include <span>
#include <string>

#include <lvgl.h>
#include "tokens.hpp"

namespace ox {
using Rgb = uint32_t;             // 0xRRGGBB
constexpr Rgb none = 0xFF000000;  // this theme doesn't draw that part
constexpr Rgb ink = 0x000000, paper = 0xEFECE2;

struct Theme {
    const char* name;  // as in the setting display.theme
    bool one_bit;      // ink and paper only: patterns of dots instead of shades
    std::array<const lv_font_t*, size_t(Role::count)> fonts;
    // Big frequencies have a cell of one width for each digit, so nothing moves while they change.
    struct Cell {
        int digit, dot;
    } number, pad;
    int chosen_border, edit_border;
    int panel_corner, tag_corner, button_corner, row_corner, card_corner;
    bool fade, glint, rain;
    int scan_lines, shade_opacity, veil_opacity, knob_box_opacity;  // percent
    struct Stop {
        float at;
        Rgb colour;
    };
    std::span<const Stop> waterfall;  // for 1-bit: how dense the dots are, black is all ink
    // What is under the spectrum's line, by strength. None: from trace_bottom to trace_top.
    std::span<const Stop> spectrum = {};
};

extern const std::array<Theme, 3> themes;
extern const std::array<std::array<Rgb, 3>, size_t(Colour::count)> colours;

const Theme& theme();
const Theme& theme_named(const std::string& name);  // the first one when there is none like that
Rgb colour(Colour which);

// Settings, Display, Colours: what is chosen there takes the place of the theme's. none is the theme's own,
// and 1-bit has only its own.
struct OwnColours {
    Rgb line = none, fill = none, shade = none, text = none;
    std::string waterfall = "theme";
    bool operator==(const OwnColours&) const = default;
};
void set_own_colours(const OwnColours& next);
std::span<const Theme::Stop> waterfall_colours();
std::span<const Theme::Stop> spectrum_colours();
int colours_changed();  // another number after every change, for what keeps colours in a table
const lv_font_t* font(Role role);
int middle_of(Role role);    // from the top of a line down to the middle of its capitals
int capitals_of(Role role);  // how high they are

// Changes every colour and letter on the screen that's showing. Nothing is built again.
void set_theme(const Theme& next);
}  // namespace ox
