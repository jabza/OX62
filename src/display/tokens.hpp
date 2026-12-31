#pragma once
// Made by tools/display/make_theme.py from data/theme-tokens.json. Change it there.
// clang-format off

namespace ox {
// What a colour is for. A screen never asks which theme is on.
enum class Colour {
    bg,  // behind Settings and first switch-on, inside a box you type in
    panel,  // behind the spectrum, the frequency scale, lists, charts and maps
    bar,  // the three top panels and the frequency bar, top of the fade
    bar_grad,  // the same, bottom of the fade
    bar_border,  // the frame of the three top panels
    strip_border,  // the frame of the frequency bar
    glint,  // the lit top edge of a panel
    row,  // a settings row, a tile, a key, a tile in first switch-on
    row_border,  // its frame
    dialog,  // a pop-up, a notice, the number pad, the ground of the apps menu; top of the fade of an app window
    dialog_grad,  // bottom of the fade of an app window
    control_border,  // the frame of a pop-up, of a box you type in, of a switch
    list_border,  // the frame of a list, a chart or a map
    dialog_border,  // the thin line after a heading
    veil,  // laid over the screen behind a pop-up, at veil_opa
    sel_bg,  // the row, tile, key or button you are on (top of the fade on a button); NR, NB, DNF, SPL, RIT, XIT when on
    sel_grad,  // bottom of the fade on a button
    sel_border,  // its frame
    sel_text,  // all text on it
    near_bg,  // the row in a list for where you are tuned; none: a dotted frame
    edited,  // frame and arrows while a turn of the knob changes the value
    text,  // names, settings, the scale
    text_value,  // the value that matters, titles, the station name
    text_soft,  // first line of a button, the value of a setting
    text_dim,  // help, status line, second words
    text_mute,  // something that is off, and hints
    text_head,  // the title of a screen, a heading row in a list
    accent,  // frequencies in a list, arrows, icons, the text cursor
    freq,  // the big frequency
    freq_step,  // the line under the digit the knob turns
    btn,  // a button, top of the fade
    btn_grad,  // bottom of the fade; the whole ground of a button that cannot be used
    btn_border,  // its frame
    btn_off_text,  // the text of a button or row that cannot be used now
    btn_off_border,  // its frame
    pill_on,  // the ground of a tag that is on
    pill_text,  // its text
    pill_off,  // the ground of a tag that is off
    pill_off_text,  // its text
    pill_border,  // the frame of a tag
    icon_on,  // a small status icon that is on
    icon_off,  // one that is off
    mode_bg,  // the mode box
    mode_border,  // its frame
    mode_text,  // the mode
    tx_bg,  // the RX and TX tags, a button that transmits or deletes
    tx_text,  // text on it
    ok,  // good, on the air
    warn,  // take care
    err,  // wrong, transmitting
    info,  // news
    air_off,  // the mark of a station not on the air
    strength_on,  // a strength bar
    strength_off,  // a strength bar not reached
    switch_bg,  // a switch that is off
    switch_off,  // its knob when off
    switch_on,  // a switch that is on
    switch_on_knob,  // its knob when on
    track,  // the part of a slider or progress bar not reached
    track_line,  // its thin frame, and the middle mark
    fill,  // the part reached
    knob,  // the knob of a slider
    meter_first,  // the first lit block of the signal meter
    meter_last,  // the last one before S9; the blocks between are mixed
    meter_over,  // blocks and numbers above S9
    needle_over,  // the needle meter above S9: arc, marks, +20 and +40 (the same red as the bars)
    meter_tip,  // the last lit block, the needle
    meter_peak,  // the strongest recent signal: a block, or the small triangle under the arc
    meter_unlit,  // a block not reached
    meter_weak,  // the frame round the blocks
    trace,  // the spectrum line, a chart line
    trace_top,  // the fill under it, top
    trace_bottom,  // the fill under it, bottom
    peak_line,  // the held peaks behind the line
    grid,  // grid lines in the spectrum, a chart or a map
    vfo_line,  // the red line where you are tuned
    shade,  // the shade of the filter, at shade_opa
    bp_cw,  // band strip: Morse
    bp_dig,  // band strip: digital
    bp_ssb,  // band strip: voice
    bp_bcn,  // band strip: beacons
    bp_text,  // the letters on the strip
    d3_wall,  // 3D: the box the picture stands in
    d3_ramp,  // 3D: the ridges, by strength from black to nearly white; none: the waterfall colours
    d3_trace,  // 3D: the newest trace, at the front
    saver,  // the falling letters; in 1-bit paper on ink, as in OpenX6X00
    saver_head,  // the first letter of each column
    count
};

// What a piece of text is for. The font and size follow from it.
enum class Role {
    scale,  // the numbers under the signal meter, on charts and maps
    strip,  // the band strip
    note,  // second line of a tile, words on a chart or a map
    small,  // status line, help, headings of settings, what a station is
    tag,  // tags in the status panel, SIGNAL and its value, the small line above the callsign
    list,  // everything in a list, the title line of an app, tile names
    text,  // settings, the frequency bar, the frequency scale, battery, pop-ups
    call,  // your callsign and grid square: letters of one width, so they end in the same place in every theme
    read,  // Morse on the main screen: letters of one width, 49 of them or more in a line
    button,  // first line of a button, a button with one line, titles
    seconds,  // the seconds of the clock
    big,  // language tiles, text being typed
    title,  // titles of first switch-on, keys of the number pad
    number,  // the frequency
    clock,  // the clock
    pad,  // the frequency being typed
    symbol,  // the small icons of the status panel
    bolt,  // in place of the battery
    count
};
}  // namespace ox
