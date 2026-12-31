#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "common/ring.hpp"
#include "gl.hpp"
#include "rain.hpp"
#include "traces.hpp"
#include "view.hpp"
#include "waterfall.hpp"

namespace ox {
// Where the radio is tuned, and the edges of its filter from there.
struct Tuned {
    double hz = 0, low_hz = 0, high_hz = 0;
};

// Settings, Display: Waterfall, Spectrum and Freq. line. What is written here is how they start.
struct SignalsLook {
    struct FreqLine {
        bool on = true;
        int width = 3;
        float shade = 1;  // of what the theme gives
        bool outside = false;
        bool operator==(const FreqLine&) const = default;
    } line;

    // The spectrum.
    int smoothing = 4;  // 0 to 10
    float level_db = 0;
    int width = 1;
    enum class Fill { off, fading, solid } fill = Fill::fading;
    bool peaks = true;
    float peak_s = 3;
    enum class Grid { off, spectrum, both } grid = Grid::spectrum;

    // The waterfall.
    int contrast = 0;  // -10 to 10
    float brighter_db = 0;
    int lines_a_row = 2;
    Waterfall::Moves moves;

    // The same in 3D.
    bool deep = false;  // it's the one that's shown
    int traces = 32, tilt = 5;
    int height = 40, floor = 12;  // 40 and 12 are as in the design
    bool deep_peaks = true, glide = true;
    Inks::Ridges ridges = Inks::Ridges::strength;
    bool operator==(const SignalsLook&) const = default;
};

// Spectrum with waterfall, or the 3D waterfall, in boxes of any size: the middle of the main screen, and a
// part of an app that shows what it hears. The graphics chip draws it, under everything LVGL draws.
class Signals {
public:
    explicit Signals(int lines = 2560);  // how many are kept: 2,560 is 91 seconds
    void add(const Line& line);
    void clear();
    // Before show(). A change that needs what's kept in another form makes it again.
    void set(const SignalsLook& look);
    const SignalsLook& look() const { return look_; }
    // Chooses the moment draw() shows: so many lines before the newest. New lines go on being kept meanwhile.
    // Like add(), it sends to the graphics chip, so it comes before any drawing.
    void show(int back);
    int lines_in(double seconds) const;  // how many lines came in the last so many seconds

    void draw_flat(const Place& place, Box spectrum, Box waterfall, const View& view, const Tuned& tuned);
    void draw_deep(const Place& place, Box box, const View& view, const Tuned& tuned);

    bool empty() const { return lines_ == 0; }

private:
    struct Past {
        View view, shown;  // where it was received, and what was on the screen then
        int64_t time_us = 0;
        bool sending = false;
        std::vector<uint8_t> levels;
    };
    const Past& past(int64_t line) const { return past_[size_t(line % kept_)]; }
    void empty_waterfalls();
    void recolour();
    void keep(const Past& line);    // in both waterfalls
    void follow(const Past& line);  // one line further, for the spectrum
    uint8_t standing(float level) const;
    void draw_grid(Box box, const View& view, float opacity);
    void draw_levels(Box box);
    void draw_tuned(Box box, const View& view, const Tuned& tuned);

    static constexpr int points_ = 512;                         // in one line, as the radio chip sends them
    static constexpr int deep_columns_ = 320, deep_most_ = 64;  // of the 3D waterfall
    static constexpr int every_ = 3;                            // lines from one of its traces to the next

    const int kept_;
    SignalsLook look_;
    Waterfall waterfall_;
    Traces now_{points_, 1, 1}, held_{points_, 1, 1}, deep_;
    GLuint table_ = make_table();
    Quads quads_;
    Rain rain_, deep_rain_;
    int colours_ = -1;  // the ones the tables were made with
    float brighter_ = 0;

    float floor_ = 0, range_ = 0;  // dBm of the noise, and dB from there to the top of the picture
    View on_screen_;
    std::vector<Past> past_;
    int64_t lines_ = 0, shown_ = 0;  // counted from the start: the newest line, and the one on the screen
    std::vector<uint8_t> deep_levels_;
    int deep_lines_ = 0;  // in the trace that is being made

    // The spectrum's line and its held peaks at the line that is shown, and how many lines ago each peak was.
    View view_;
    std::vector<float> smooth_, peak_, peak_age_;
};

// The distance between two lines of the grid, and between two numbers of the scale: about five fit.
double grid_step(double span_hz);
}  // namespace ox
