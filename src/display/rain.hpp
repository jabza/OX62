#pragma once
// SPDX-License-Identifier: GPL-3.0-only
//
// The rain of OpenX6X00's Matrix theme, taken over as it is: what falls where and when, every letter, every
// colour. The one over the whole screen, and the letters of both, are from src/screen_saver.c of
// https://github.com/Guru-RF/OpenX6X00, which says:
//
//     OpenX6X00 - the screensavers
//     The rain of VFO-Knob's screensaver (components/ui/saver.c, by the same author)
//     Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
//
// The one behind the signals is from src/matrix_code.c of the Matrix theme, which was made in a fork of
// OpenX6X00. That file names no author.
//
// Both are under the LGPL 2.1 or later. Section 3 of that licence allows the GPL instead, and here it's
// version 3. Changed for OX62 on 31 December 2026: C++ instead of C, OX62's clock, and the graphics chip
// draws the letters, where the originals wrote each dot themselves.
#include <array>
#include <cstdint>

#include "gl.hpp"
#include "view.hpp"

namespace ox {
// Behind the spectrum and the 3D waterfall. It moves on when it's drawn, and never asks for a picture itself.
// Each place that shows it has one of its own.
class Rain {
public:
    static constexpr int cell_w = 10, cell_h = 16;  // of one letter
    // Over the box's ground (Colour::panel), under everything else. While sending it's red, and more, longer
    // and faster.
    void draw(const Place& place, Box box, bool sending);

private:
    static constexpr int columns = 800 / cell_w, most_rows = 480 / cell_h + 1;
    struct Column {
        int16_t head;     // the row of its first letter
        uint8_t len;      // the letters after it
        uint16_t period;  // ms a row
        uint32_t due;
        std::array<uint8_t, most_rows> sign;
    };
    void drop_new(Column& c, uint32_t now, int rows, bool first);
    void fall(int h, bool sending);

    std::array<Column, columns> columns_{};
    int h_ = 0;  // the height it falls through, 0: none yet
    bool sending_ = false;
    uint32_t seed_ = 0;
};

// Over the whole screen when the radio is left alone, in place of everything else.
class FullRain {
public:
    static constexpr int cell_w = 16, cell_h = 24;
    // How many times as long a step takes: 1 is Normal, 2 is Slow and 3 is Very slow. It only gets ready: the
    // first move() after it is true, so there's one place that draws.
    void start(int slow);
    // On to now, 15 times a second at most. False when there's nothing new to draw.
    bool move();
    void draw(const Place& place) const;

private:
    static constexpr int columns = 800 / cell_w, rows = 480 / cell_h;
    struct Column {
        int16_t head;  // below 0 it's still above the screen
        uint8_t len;
        uint16_t period;
        uint32_t due;
        bool waits;  // it came back and hasn't moved yet
        std::array<uint8_t, rows> sign;
    };
    void reset(Column& c, uint32_t now, bool first);
    bool step(uint32_t now);

    std::array<Column, columns> columns_{};
    int slow_ = 1;
    bool begins_ = false;  // the picture it starts with hasn't been drawn
    uint32_t moved_ = 0;
    uint32_t seed_ = 0x2545F491;
};
}  // namespace ox
