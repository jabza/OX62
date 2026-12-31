#include "signals_look.hpp"

#include <algorithm>

namespace ox {
SignalsLook signals_look(const Services& services) {
    const auto on = [&](const char* name) { return services.setting(name, true); };
    const auto number = [&](const char* name, int start, int least, int most) {
        return std::clamp(services.setting(name, start), least, most);
    };
    SignalsLook look;
    look.line = {on("display.freq_line"), number("display.freq_line_width", 3, 1, 5),
                 float(number("display.freq_line_shade", 75, 0, 100)) / 75,
                 services.setting("display.freq_line_shade_where", "inside") == "outside"};

    look.smoothing = number("display.sp_smoothing", 4, 0, 10);
    look.level_db = float(number("display.sp_level_db", 0, -20, 20));
    look.width = number("display.sp_line_px", 1, 1, 3);
    const std::string fill = services.setting("display.sp_fill", "fading"),
                      grid = services.setting("display.sp_grid", "spectrum");
    using enum SignalsLook::Fill;
    look.fill = fill == "off" ? off : fill == "solid" ? solid : fading;
    look.peaks = on("display.sp_peak");
    look.peak_s = float(number("display.sp_peak_s", 3, 1, 10));
    using Grid = SignalsLook::Grid;
    look.grid = grid == "off" ? Grid::off : grid == "both" ? Grid::both : Grid::spectrum;

    look.contrast = number("display.wf_contrast", 0, -10, 10);
    look.brighter_db = float(number("display.wf_level_db", 0, -20, 20));
    const std::string speed = services.setting("display.wf_speed", "normal");
    look.lines_a_row = speed == "slow" ? 4 : speed == "fast" ? 1 : 2;
    look.moves = {on("display.wf_smooth"), on("display.wf_moves")};

    look.deep = services.setting("display.waterfall", "2d") == "3d";
    look.traces = number("display.wf3d_depth", 32, 8, 64);
    look.tilt = number("display.wf3d_tilt", 5, 0, 10);
    look.height = number("display.wf3d_height", 40, 20, 60);
    look.floor = number("display.wf3d_floor", 12, 0, 40);
    look.deep_peaks = on("display.wf3d_peaks");
    look.glide = on("display.wf3d_smooth");
    const std::string colours = services.setting("display.wf3d_colours", "strength");
    using Ridges = Inks::Ridges;
    look.ridges = colours == "waterfall" ? Ridges::waterfall
                  : colours == "blue"    ? Ridges::blue
                                         : Ridges::strength;
    return look;
}

// "#4dff7d". "theme", and anything else, is the theme's own.
static Rgb chosen(const Services& services, const char* name) {
    const std::string text = services.setting(name, "theme");
    if (text.size() != 7 || text[0] != '#' ||
        text.find_first_not_of("0123456789abcdefABCDEF", 1) != text.npos)
        return none;
    return Rgb(std::stoul(text.substr(1), nullptr, 16));
}

OwnColours own_colours(const Services& services) {
    return {chosen(services, "display.spectrum_line_colour"),
            chosen(services, "display.spectrum_fill_colour"), chosen(services, "display.filter_shade_colour"),
            chosen(services, "display.text_colour"), services.setting("display.waterfall_colours", "theme")};
}
}  // namespace ox
