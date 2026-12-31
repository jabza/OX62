#pragma once
#include <cstdint>
#include <vector>

#include "gl.hpp"
#include "view.hpp"

namespace ox {
// Rows of the colour table the traces use.
enum class Ink { ridge, body, trace, under_trace, peak, under_peak, newest, newest_body, count };

// Where a set of traces lies on the screen. Row 0 is the nearest.
struct Lay {
    float foot, height;  // bottom line, and pixels at full level
    float left = 0, width = 800;
    float shrink = 0, rise = 0;  // what each row further back loses in size and climbs in pixels
    float first = 0;             // how far back row 0 is, for the glide between two lines
    float fade = 0;              // colour lost per row
};

// Lines with a filled body under them: the spectrum with one row, the 3D waterfall with up to 64. Their shape
// stays in the graphics chip. Only the levels of a new row are sent. More rows can be kept than are shown, to
// go back in time.
class Traces {
public:
    Traces(int columns, int most, int kept);  // most: how many rows one picture can have
    void add(const std::vector<uint8_t>& levels, const View& from);  // the newest row; the oldest goes
    void clear();
    // Every row lands where its frequencies are now, so the picture moves along while tuning. table is from
    // make_table().
    void draw_all(const Place& place, const Lay& lay, const View& view, GLuint table, int rows,
                  int back) const;
    // dots: in 1-bit, one dot in four instead of all ink.
    void draw_body(const Place& place, const Lay& lay, const View& view, GLuint table, Ink ink,
                   bool dots = false) const;
    void draw_line(const Place& place, const Lay& lay, const View& view, GLuint table, Ink ink, float width,
                   float opacity = 1) const;

private:
    struct Pen {
        Ink line, body;
        float width, opacity;
        bool dots;
    };
    struct Part {
        int row, rows;        // counted from the oldest one
        int first, of_a_row;  // indices
    };
    void draw(const Place&, const Lay&, const View&, GLuint table, const Pen&, int back, const Part&) const;

    static constexpr int corners_ = 4;         // of each column: body top, body foot, line above, line below
    const int columns_, most_, kept_, piece_;  // piece_: indices in one row's body, and as many in its line
    const int at_once_;                        // rows OpenGL ES 2 can draw in one go
    int newest_ = 0;
    std::vector<uint8_t> packed_;
    double zero_ = 0;            // frequencies are kept as the distance from here, which fits a 32 bit float
    std::vector<View> origins_;  // of every row in the buffer
    GLuint shape_, levels_, from_, order_;
};

// What the ridges of the 3D waterfall are coloured by, and whether the spectrum's fill fades towards its
// foot.
struct Inks {
    enum class Ridges { strength, waterfall, blue } ridges = Ridges::strength;
    bool fading = true;
    bool operator==(const Inks&) const = default;
};
GLuint make_table();  // the colours of all traces
void fill_table(GLuint table, Inks inks);
}  // namespace ox
