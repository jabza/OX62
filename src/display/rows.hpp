#pragma once
// What Settings, the menus and first switch-on are made of: rows, headings and tiles.
#include <string>

#include "look.hpp"

namespace ox {
struct SettingLook {
    std::string name, value;
    bool quiet = false;  // the value is Off, None or not known yet
    bool news = false;   // a dot after the name: there is something new in it
    Is is = Is::plain;
    bool opens = false;  // an arrow: it has a page of its own
    enum class Control { none, choices, on_off, slider, swatch } control = Control::none;
    bool on = false;  // of a switch
    int slider = 0;   // thousandths
    int middle = -1;  // of one that goes both ways: where it begins, in thousandths
    int room = 0;     // for its value: the widest in the column, so that all sliders line up
    Colour swatch =
        Colour::text;       // with Control::swatch: choices of a colour, and here it is, before its name
    Rgb own_swatch = none;  // a colour that isn't the theme's
    bool operator==(const SettingLook&) const = default;
};
constexpr int setting_width = 382, setting_height = 50;  // 56 from one to the next
void draw_setting(Canvas& canvas, const SettingLook& look);

struct HeadingLook {
    Icon icon = Icon::none;
    std::string text;
    bool operator==(const HeadingLook&) const = default;
};
constexpr int heading_height = 24;  // 30 to the next row
void draw_heading(Canvas& canvas, const HeadingLook& look);

// An app, a language, a town, a network: something to choose, with an icon, a second line or neither.
struct TileLook {
    std::string name, line;
    Icon icon = Icon::none;
    Is is = Is::plain;
    Role role = Role::list;  // of the name
    bool centred = false;    // a key of the number pad or of the keyboard
    bool news = false;       // a dot in its corner
    bool operator==(const TileLook&) const = default;
};
void draw_tile(Canvas& canvas, const TileLook& look);

// "Display > Waterfall" above a page of Settings, and the help for the chosen row.
struct PathLook {
    std::string parent, name, help;
    std::string between = {};  // "Connect > Wi-Fi > Networks": one level more
    bool operator==(const PathLook&) const = default;
};
constexpr Box path_box{0, 70, 800, 34};
void draw_path(Canvas& canvas, const PathLook& look);
}  // namespace ox
