#pragma once
// A list with thousands of rows costs as much as one with seven: only the rows on the screen are asked for.
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "draw.hpp"
#include "flags.hpp"
#include "glide.hpp"
#include "keys.hpp"

namespace ox {
struct Column {
    int x = 0;
    // point: decimal points meet
    enum Kind { left, right, centred, point, mark, bars, flag, lock } kind = left;
    int width = 0;  // longer words are cut and end in "…"
    Colour colour = Colour::text_dim;
    bool operator==(const Column&) const = default;
};

struct Row {
    // One for each column. In a mark column "1" is on the air and "0" is not; in a column of bars "0" to "4";
    // in a column of flags two letters like "gb"; in a lock column "1" is a lock, and anything else its
    // words.
    std::vector<std::string> cells;
    // Its first cell goes over the whole row, a second one stands at the right, and the ring steps over it.
    bool heading = false;
    bool near = false;                 // it's where you're tuned
    std::vector<Column> columns = {};  // its own, when they aren't the list's: a search box as the first row
    int progress = -1;                 // thousandths: a thin line along its foot says how far something is
    // What it is, whatever place it has: its id, a callsign. The list then knows it again when others come
    // and go: the chosen one stays chosen, and the rows glide. Without one it's known by its number.
    std::string key = {};
    bool operator==(const Row&) const = default;
};

class List {
public:
    // Where rows come in by themselves.
    enum class Newest {
        nowhere,
        // They make room downwards, and what you've chosen stays where it is on the screen. Until then the
        // ring is on the newest.
        top,
        // Nobody is chosen at first, and the list follows the newest. Then it stands still, and new ones come
        // in out of sight. Turning past the last row lets go again.
        bottom
    };
    // Two lines of status under it leave 203 dots, which is seven rows of 29.
    List(lv_obj_t* parent, std::vector<Column> columns, Box box, int rows = 7,
         Newest newest = Newest::nowhere);

    // row(i) is called for the few that are on the screen, and only what changed is drawn. of says which list
    // it is: with another filter, order or mode it's another one, and nothing glides.
    void show(int count, std::function<Row(int)> row, const std::string& of = "");
    // In an empty list: what's missing, and what to do about it.
    void empty(std::string what, std::string help, int beside = 0);  // beside: also under so many rows

    int first() const { return first_; }                            // the row at its top
    int chosen() const { return chosen_ < count_ ? chosen_ : -1; }  // -1 in an empty list, or nobody is
    void choose(int row);  // also before show() has brought the row. With the newest at the bottom -1 lets go
    bool turn(int clicks);  // of the outer ring. False at the ends
    // The same, but turning quickly goes 3 and then 10 rows a click when there are 50 or more.
    bool turn(const Turn& turn);
    void keep_in_the_middle() { middle_ = true; }  // the chosen row, and the list moves
    void columns(std::vector<Column> columns);
    void hide(bool hidden);

private:
    struct Shown {
        Row row;
        std::vector<Column> columns;
        bool chosen = false;
        int high = 0;    // of the whole row
        int hidden = 0;  // dots at its top, while the others are still making room for it
        bool operator==(const Shown&) const = default;
    };
    // A row that is in sight, or on its way in or out. Dots from the top of the list.
    struct Place {
        int row = 0;
        Row shown;
        std::string key;
        int from = 0, to = 0;
        bool in_gap = false;  // it stands still between two that move apart
    };
    struct Window {  // nothing of a row is seen outside the list
        Window(lv_obj_t* parent, Box box);
        ~Window() { lv_obj_delete(object); }
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;
        lv_obj_t* object;
    };
    struct Scroll {
        int y = 0, h = 0;
        int chosen_from = 0, chosen_to = 0;  // where the chosen row lies beside it
        bool operator==(const Scroll&) const = default;
    };
    struct Nothing {
        std::string what, help;
        int above = 0;  // dots of rows
        bool operator==(const Nothing&) const = default;
    };
    void refresh();
    void follow_the_chosen();
    int look_for(const std::string& key, int near) const;
    std::vector<Place> places(int from, int to) const;
    void lay_out();
    void find_ways(std::vector<Place>& places);
    void draw_rows();
    void settle();
    void draw_scroll_mark();
    int y_of(const Place& place) const { return place.to + glide_.left(place.from - place.to); }
    bool in_view(const Place& place) const { return place.to >= 0 && place.to < rows_shown_ * high_; }
    int stride(int way);
    bool heading(int row) const { return row >= 0 && row < count_ && row_(row).heading; }
    static void draw_row(Canvas& canvas, const Shown& shown);
    static void draw_scroll(Canvas& canvas, const Scroll& scroll);
    static void draw_nothing(Canvas& canvas, const Nothing& nothing);

    std::vector<Column> columns_;
    Box box_;
    const int rows_shown_, high_;
    const Newest newest_;
    Window window_;
    std::vector<Drawn<Shown>> rows_;  // the last one is for the chosen row, so that it's over the others
    std::vector<Place> places_;       // from the top down
    Glide glide_;
    Drawn<Scroll> scroll_;
    Drawn<Nothing> nothing_;
    std::function<Row(int)> row_;
    std::string of_, chosen_key_;
    int count_ = 0, first_ = 0, chosen_ = 0, beside_ = 0;
    bool hidden_ = false, middle_ = false;
    bool touched_ = false;               // somebody has chosen
    std::array<uint32_t, 8> clicked_{};  // when the ring last clicked, all in the same direction
    size_t clicks_ = 0;
    int way_ = 0;
};

// How strong a network is, 0 to 4, standing on foot.
void draw_bars(Canvas& canvas, int x, int foot, int strength, bool chosen);
}  // namespace ox
