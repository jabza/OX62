#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "gl.hpp"
#include "view.hpp"

namespace ox {
// The 2D waterfall. The rows are kept in a texture that works as a ring, so a new one is one row to send and
// nothing ever moves in memory. Colours are looked up while drawing, so a new theme also recolours the old
// rows.
class Waterfall {
public:
    // points: how many levels each line has. rows: how many are kept, a power of two so that the ring can
    // repeat, and more than the box is high.
    Waterfall(int points, int rows);
    // contrast is how many times as far a level gets from that of the noise, and brighter is added to it.
    void recolour(float noise, float contrast, float brighter);
    void start(int lines_a_row);  // empty again, with so many lines in each row
    // The strongest of its lines make a row. shown is the part of the band that's on the screen now, for a
    // picture that doesn't move when the radio is tuned.
    void add(const std::vector<uint8_t>& levels, const View& from, const View& shown);

    struct Moves {
        bool smooth = true;     // glides, and has no hard edges between two points
        bool with_dial = true;  // an old signal moves to where its frequency is now
        bool operator==(const Moves&) const = default;
    };
    // back: how many lines before the newest one is at the top.
    void draw(const Place& place, Box box, const View& view, int back, Moves moves);

private:
    struct Row {
        View from, shown;  // where it was received, and what was on the screen then
        bool operator==(const Row&) const = default;
    };
    void next_row();

    const int points_, rows_;
    std::vector<Row> ring_;
    int newest_ = 0;                   // the row that is being made
    int lines_a_row_ = 1, lines_ = 0;  // in the row that is being made
    std::vector<uint8_t> strongest_;   // of those lines
    std::vector<std::array<float, 4>> corners_;

    struct Program {
        GLuint id;
        GLint place;
    };
    Program shades_, dots_;
    GLuint rows_texture_, palette_, pattern_, buffer_;
    bool smooth_ = false;
};
}  // namespace ox
