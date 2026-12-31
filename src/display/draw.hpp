#pragma once
// What every part of a screen is made of. A part is one thing on the screen: a box, what it shows, and a
// function that draws it. All places are dots of the whole screen, as in docs/display.md. Text is placed by
// the middle of its capitals, never by the height of its line.
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <lvgl.h>
#include "icons.hpp"
#include "plates.hpp"
#include "theme.hpp"
#include "view.hpp"

namespace ox {
enum class Side { left, middle, right };

struct Lettering {
    Side side = Side::left;  // which end of the words x is
    int most = 0;            // words wider than this are cut and end in "…"
    int spacing = 0;         // extra between letters
};

int width_of(std::string_view text, Role role, int spacing = 0);
int width_of(Icon icon);  // of what's drawn, without the empty dots around it
std::string cut(std::string_view text, Role role, int most, int spacing = 0);
// Words that are a little too wide stand 1 or 2 dots a letter closer, in 1-bit only 1. When that isn't
// enough, 0: they're cut.
int spacing_to_fit(std::string_view text, Role role, int most);
// Over as many lines as it needs, but not more than most_lines; the last one is cut.
std::vector<std::string> lines_of(std::string_view text, Role role, int width, size_t most_lines);

class Canvas {
public:
    Canvas(lv_layer_t* layer, Box box) : box(box), layer_(layer) {}

    const Box box;  // the part that's being drawn

    void fill(Box where, Colour with, int corner = 0, int percent = 100);
    void fill(Box where, Rgb with, int corner = 0, int percent = 100);
    void frame(Box where, Colour with, int width = 1, int corner = 0);
    void plate(Box where, Plate which);
    // Answers how wide the words are. middle is that of the capitals. With Side::middle what's drawn of them
    // has the same space on both sides, whatever letters they begin and end with.
    int words(std::string_view text, Role role, Colour with, float x, float middle, Lettering how = {});
    // A number in cells of one width, ending at right. Answers where each letter's cell begins.
    std::vector<int> digits(const std::string& number, Role role, Theme::Cell cell, Colour with, int right,
                            float middle);
    // y is its middle. So is x, or else it's where what's drawn begins or ends.
    void icon(Icon which, Colour with, float x, float y, Side side = Side::middle);
    void symbol(uint32_t letter, Role role, Colour with, float x, float y);
    void picture(const lv_image_dsc_t& picture, int x, int y);
    void line(float x0, float y0, float x1, float y1, Colour with, int width = 1);
    void arc(int x, int y, int radius, int width, float from, float to, Colour with);  // degrees, 270 is up
    void ring(float x, float y, float radius, float width, Colour with);
    void dot(float x, float y, float radius, Colour with);
    void triangle(const lv_point_t (&corners)[3], Colour with);
    // 1-bit has no grey to dim something with, so every second dot is left out. Nothing in the other themes.
    void pale(Box where);
    // One dot in eight, for what is see-through in the other themes.
    void dots(Box where, Colour with);

    bool seen(Box where) const;  // some of it has to be drawn now

private:
    lv_layer_t* layer_;
};

// The one way things get on the screen. T is a plain struct that says what is shown; two that are equal look
// the same, so show() can be called as often as you like and only draws when something changed.
template <class T>
class Drawn {
public:
    using Draw = void (*)(Canvas&, const T&);

    Drawn(lv_obj_t* parent, Box box, Draw draw)
        : kept_(std::make_unique<Kept>(T{}, draw, lv_obj_create(parent))) {
        auto* object = kept_->object;
        lv_obj_remove_style_all(object);
        lv_obj_set_scrollable(object, false);
        lv_obj_add_event_cb(object, on_draw, LV_EVENT_DRAW_MAIN, kept_.get());
        place(box);
    }
    ~Drawn() {
        if (kept_) lv_obj_delete(kept_->object);
    }
    Drawn(Drawn&&) = default;
    Drawn& operator=(Drawn&&) = delete;

    void show(T next) {
        if (next == kept_->shown) return;
        kept_->shown = std::move(next);
        redraw();
    }
    const T& shown() const { return kept_->shown; }
    void redraw() { lv_obj_invalidate(kept_->object); }
    void redraw(Box where) {
        const lv_area_t area{where.x, where.y, where.x + where.w - 1, where.y + where.h - 1};
        lv_obj_invalidate_area(kept_->object, &area);
    }
    void place(Box box) {
        if (box == box_) return;
        box_ = box;
        lv_obj_set_pos(kept_->object, box.x, box.y);
        lv_obj_set_size(kept_->object, box.w, box.h);
    }
    const Box& box() const { return box_; }
    void hide(bool hidden) { lv_obj_set_hidden(kept_->object, hidden); }

protected:
    // For parts that redraw less than all of themselves.
    T& change() { return kept_->shown; }

private:
    struct Kept {
        T shown;
        Draw draw;
        lv_obj_t* object;
    };
    static void on_draw(lv_event_t* event) {
        const auto& kept = *static_cast<Kept*>(lv_event_get_user_data(event));
        lv_area_t a;
        lv_obj_get_coords(kept.object, &a);
        Canvas canvas(lv_event_get_layer(event), {a.x1, a.y1, a.x2 - a.x1 + 1, a.y2 - a.y1 + 1});
        kept.draw(canvas, kept.shown);
    }
    std::unique_ptr<Kept> kept_;
    Box box_;
};
}  // namespace ox
