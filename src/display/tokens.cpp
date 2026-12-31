// Made by tools/display/make_theme.py from data/theme-tokens.json. Change it there.
// clang-format off
#include "theme.hpp"

extern "C" {
LV_FONT_DECLARE(ox_1bit_12)
LV_FONT_DECLARE(ox_1bit_14)
LV_FONT_DECLARE(ox_1bit_16)
LV_FONT_DECLARE(ox_1bit_20)
LV_FONT_DECLARE(ox_1bit_22)
LV_FONT_DECLARE(ox_1bit_28)
LV_FONT_DECLARE(ox_1bit_32)
LV_FONT_DECLARE(ox_1bit_44)
LV_FONT_DECLARE(ox_matrix_12)
LV_FONT_DECLARE(ox_matrix_14)
LV_FONT_DECLARE(ox_matrix_16)
LV_FONT_DECLARE(ox_matrix_18)
LV_FONT_DECLARE(ox_matrix_20)
LV_FONT_DECLARE(ox_matrix_22)
LV_FONT_DECLARE(ox_matrix_24)
LV_FONT_DECLARE(ox_matrix_32)
LV_FONT_DECLARE(ox_matrix_34)
LV_FONT_DECLARE(ox_matrix_42)
LV_FONT_DECLARE(ox_symbols_16)
LV_FONT_DECLARE(ox_symbols_22)
LV_FONT_DECLARE(ox_xiegu_12)
LV_FONT_DECLARE(ox_xiegu_14)
LV_FONT_DECLARE(ox_xiegu_15)
LV_FONT_DECLARE(ox_xiegu_18)
LV_FONT_DECLARE(ox_xiegu_20)
LV_FONT_DECLARE(ox_xiegu_24)
LV_FONT_DECLARE(ox_xiegu_32)
LV_FONT_DECLARE(ox_xiegu_bold_12)
LV_FONT_DECLARE(ox_xiegu_bold_15)
LV_FONT_DECLARE(ox_xiegu_bold_20)
LV_FONT_DECLARE(ox_xiegu_freq_21)
LV_FONT_DECLARE(ox_xiegu_freq_28)
LV_FONT_DECLARE(ox_xiegu_mono_20)
LV_FONT_DECLARE(ox_xiegu_mono_22)
LV_FONT_DECLARE(ox_xiegu_mono_36)
}

namespace ox {
namespace {
constexpr Theme::Stop waterfall_matrix[] = {{0.0f, 0x000000}, {0.0667f, 0x00121e}, {0.1333f, 0x002236}, {0.2f, 0x003a4e}, {0.2667f, 0x005c4a}, {0.3333f, 0x009c3a}, {0.4f, 0x28d03c}, {0.4667f, 0x78ec40}, {0.5333f, 0xc0f83c}, {0.6f, 0xf0f840}, {0.6667f, 0xffe450}, {0.7333f, 0xffc832}, {0.8f, 0xffd880}, {0.8667f, 0xffecc0}, {0.9333f, 0xfffaf0}, {1.0f, 0xffffff}};
constexpr Theme::Stop spectrum_matrix[] = {{0.0f, 0x083c1a}, {0.13f, 0x0a5024}, {0.24f, 0x0c722f}, {0.3333f, 0x149c3a}, {0.4f, 0x2cc83c}, {0.4667f, 0x78ec40}, {0.5333f, 0xc0f83c}, {0.6f, 0xf0f840}, {0.6667f, 0xffe450}, {0.7333f, 0xffc832}, {1.0f, 0xff9620}};
constexpr Theme::Stop waterfall_xiegu[] = {{0.0f, 0x000078}, {0.1f, 0x1c28e1}, {0.2f, 0x2850ff}, {0.42f, 0x00c8ff}, {0.62f, 0x5aff78}, {0.8f, 0xffe600}, {1.0f, 0xff3200}};
constexpr Theme::Stop waterfall_1bit[] = {{0.0f, 0xffffff}, {0.17f, 0xffffff}, {0.33f, 0xd8d8d8}, {0.5f, 0xa8a8a8}, {0.67f, 0x707070}, {0.83f, 0x383838}, {1.0f, 0x000000}};
}  // namespace

const std::array<std::array<Rgb, 3>, size_t(Colour::count)> colours = {{
    {0x000300, 0x000000, 0xefece2},  // bg
    {0x000000, 0x000000, 0xefece2},  // panel
    {0x051c0e, 0x15191b, 0xefece2},  // bar
    {0x020b05, 0x0b0d0e, 0xefece2},  // bar_grad
    {0x0d4a20, 0x66777b, 0x000000},  // bar_border
    {0x11602a, 0x66777b, 0x000000},  // strip_border
    {0x00ff40, 0x93a4a7, none},  // glint
    {0x072a13, 0x1a1e20, 0xefece2},  // row
    {0x0b4a1e, 0x4c5a60, 0x000000},  // row_border
    {0x020d06, 0x101416, 0xefece2},  // dialog
    {0x010602, 0x0b0d0e, 0xefece2},  // dialog_grad
    {0x1f9a48, 0x8fa3a8, 0x000000},  // control_border
    {0x06240f, 0x32383b, 0x000000},  // list_border
    {0x11602a, 0x4c5a60, 0x000000},  // dialog_border
    {0x000500, 0x000000, 0xefece2},  // veil
    {0x0b4a22, 0x566669, 0x000000},  // sel_bg
    {0x063016, 0x4c5c60, 0x000000},  // sel_grad
    {0x4dff7d, 0xc9d6d8, 0x000000},  // sel_border
    {0xe4ffea, 0xffffff, 0xefece2},  // sel_text
    {0x07301a, 0x2b3437, none},  // near_bg
    {0xffc832, 0xffe04a, 0x000000},  // edited
    {0xbaf7c8, 0xffffff, 0x000000},  // text
    {0xe4ffea, 0xffffff, 0x000000},  // text_value
    {0x86eaa2, 0xc4d0d3, 0x000000},  // text_soft
    {0x64c983, 0xa9b8bc, 0x000000},  // text_dim
    {0x4cab6a, 0x8fa3a8, 0x000000},  // text_mute
    {0x3dff6e, 0x00c832, 0x000000},  // text_head
    {0x4dff7d, 0x00c832, 0x000000},  // accent
    {0xbaf7c8, 0x00c832, 0x000000},  // freq
    {0x4dff7d, 0x00c832, 0x000000},  // freq_step
    {0x04180b, 0x1a1e20, 0xefece2},  // btn
    {0x020c05, 0x0b0d0e, 0xefece2},  // btn_grad
    {0x0f5226, 0x32383b, 0x000000},  // btn_border
    {0x419d5e, 0x748a93, 0x000000},  // btn_off_text
    {0x08280f, 0x1c2022, 0x000000},  // btn_off_border
    {none, 0xffffff, 0x000000},  // pill_on
    {0xbaf7c8, 0x1c2429, 0xefece2},  // pill_text
    {none, 0x33424d, 0xefece2},  // pill_off
    {0x4cab6a, 0x9bb1b6, 0x000000},  // pill_off_text
    {0x0f5226, none, 0x000000},  // pill_border
    {0x3dff6e, 0x00c832, 0x000000},  // icon_on
    {0x257542, 0x586a71, 0x000000},  // icon_off
    {0x00c83a, 0x5cc1ff, 0x000000},  // mode_bg
    {0x4dff7d, 0x5cc1ff, 0x000000},  // mode_border
    {0x001a06, 0x06202e, 0xefece2},  // mode_text
    {0xc02c1e, 0xc8321e, 0x000000},  // tx_bg
    {0xe4ffea, 0xffffff, 0xefece2},  // tx_text
    {0x3dff6e, 0x38ff38, 0x000000},  // ok
    {0xffc832, 0xffe04a, 0x000000},  // warn
    {0xff3e2c, 0xff4a3a, 0x000000},  // err
    {0x5ae0c8, 0x5cc1ff, 0x000000},  // info
    {0x808080, 0x808080, 0x000000},  // air_off
    {0x3dff6e, 0x00c832, 0x000000},  // strength_on
    {0x17552e, 0x39474c, 0x000000},  // strength_off
    {0x0b3218, 0x1a1e20, 0xefece2},  // switch_bg
    {0x3f9a5a, 0x8fa3a8, 0x000000},  // switch_off
    {0x4dff7d, 0x00c832, 0x000000},  // switch_on
    {0x001a06, 0x000000, 0xefece2},  // switch_on_knob
    {0x0b3218, 0x33424d, 0xefece2},  // track
    {0x0f5226, 0x4c5a60, 0x000000},  // track_line
    {0x00c83a, 0x4f9dff, 0x000000},  // fill
    {0xe4ffea, 0xffffff, 0x000000},  // knob
    {0x006e28, 0x4f9dff, 0x000000},  // meter_first
    {0x00dc37, 0x4f9dff, 0x000000},  // meter_last
    {0xff3e2c, 0xff4a3a, 0x000000},  // meter_over
    {0xff3e2c, 0xff4a3a, 0x000000},  // needle_over
    {0xc8ffc8, 0xffffff, 0x000000},  // meter_tip
    {0xe4ffea, 0xffffff, 0x000000},  // meter_peak
    {0x0b3218, 0x39474c, none},  // meter_unlit
    {0x17552e, 0x4c5a60, 0x000000},  // meter_weak
    {0x7dff9e, 0x38ff38, 0x000000},  // trace
    {0x4dff7d, 0x00ff00, none},  // trace_top
    {0x083c1a, 0x00ff00, none},  // trace_bottom
    {0x2f7a45, 0x8fa3a8, 0x000000},  // peak_line
    {0x0d4a20, 0x39474c, 0x000000},  // grid
    {0xff3e2c, 0xff4a1c, 0x000000},  // vfo_line
    {0xff3e2c, 0xffff00, none},  // shade
    {0x12806e, 0x0f7a70, 0xefece2},  // bp_cw
    {0x66740c, 0x66700c, 0xefece2},  // bp_dig
    {0x0f7a32, 0x137a35, 0xefece2},  // bp_ssb
    {0x5b6b74, 0x5b6b74, 0x000000},  // bp_bcn
    {0xe4ffea, 0xffffff, 0x000000},  // bp_text
    {0x0b3218, 0x33424d, 0x000000},  // d3_wall
    {0x10e048, none, none},  // d3_ramp
    {0xc8ffc8, 0xffffff, 0x000000},  // d3_trace
    {0x00ff40, 0x00c832, 0xefece2},  // saver
    {0xc8ffc8, 0xffffff, 0xefece2},  // saver_head
}};

const std::array<Theme, 3> themes = {{
    {.name = "matrix",
     .one_bit = false,
     .fonts = {&ox_matrix_12, &ox_matrix_14, &ox_matrix_14, &ox_matrix_16, &ox_matrix_16, &ox_matrix_18, &ox_matrix_20, &ox_matrix_20, &ox_matrix_22, &ox_matrix_20, &ox_matrix_18, &ox_matrix_24, &ox_matrix_32, &ox_matrix_32, &ox_matrix_34, &ox_matrix_42, &ox_symbols_22, &ox_symbols_16},
     .number = {17, 17},
     .pad = {26, 26},
     .chosen_border = 2,
     .edit_border = 2,
     .panel_corner = 3,
     .tag_corner = 3,
     .button_corner = 3,
     .row_corner = 8,
     .card_corner = 12,
     .fade = true,
     .glint = true,
     .rain = true,
     .scan_lines = 27,
     .shade_opacity = 30,
     .veil_opacity = 60,
     .knob_box_opacity = 84,
     .waterfall = waterfall_matrix,
     .spectrum = spectrum_matrix},
    {.name = "xiegu",
     .one_bit = false,
     .fonts = {&ox_xiegu_12, &ox_xiegu_bold_12, &ox_xiegu_14, &ox_xiegu_15, &ox_xiegu_bold_15, &ox_xiegu_18, &ox_xiegu_20, &ox_xiegu_mono_22, &ox_xiegu_mono_22, &ox_xiegu_bold_20, &ox_xiegu_mono_20, &ox_xiegu_24, &ox_xiegu_32, &ox_xiegu_freq_21, &ox_xiegu_mono_36, &ox_xiegu_freq_28, &ox_symbols_22, &ox_symbols_16},
     .number = {20, 9},
     .pad = {27, 12},
     .chosen_border = 2,
     .edit_border = 2,
     .panel_corner = 6,
     .tag_corner = 2,
     .button_corner = 3,
     .row_corner = 6,
     .card_corner = 8,
     .fade = true,
     .glint = false,
     .rain = false,
     .scan_lines = 0,
     .shade_opacity = 25,
     .veil_opacity = 60,
     .knob_box_opacity = 84,
     .waterfall = waterfall_xiegu},
    {.name = "1bit",
     .one_bit = true,
     .fonts = {&ox_1bit_12, &ox_1bit_14, &ox_1bit_14, &ox_1bit_16, &ox_1bit_16, &ox_1bit_20, &ox_1bit_22, &ox_1bit_22, &ox_1bit_22, &ox_1bit_22, &ox_1bit_20, &ox_1bit_28, &ox_1bit_32, &ox_1bit_32, &ox_1bit_32, &ox_1bit_44, &ox_symbols_22, &ox_symbols_16},
     .number = {16, 16},
     .pad = {22, 22},
     .chosen_border = 0,
     .edit_border = 3,
     .panel_corner = 0,
     .tag_corner = 0,
     .button_corner = 0,
     .row_corner = 0,
     .card_corner = 0,
     .fade = false,
     .glint = false,
     .rain = false,
     .scan_lines = 0,
     .shade_opacity = 12,
     .veil_opacity = 50,
     .knob_box_opacity = 100,
     .waterfall = waterfall_1bit},
}};
}  // namespace ox
