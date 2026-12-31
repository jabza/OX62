#include "bar.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "words.hpp"

namespace ox {
using enum Colour;
constexpr float middle = 91;
constexpr int right_of_dial = 450;

int digit_of(double step_hz) {
    if (!(step_hz >= 1)) return -1;
    const int place = std::min(int(std::log10(step_hz) + 1e-9), 8);
    return place + place / 3;
}

static int width_of_dial(const std::string& dial) {
    const auto& cell = theme().number;
    const auto dots = std::count(dial.begin(), dial.end(), '.');
    return int(dots) * cell.dot + int(std::ssize(dial) - dots) * cell.digit;
}

static void draw_left(Canvas& c, const BarLook& look, int room) {
    using enum BarLook::Left;
    if (look.left == sending) {
        const std::string shown = cut(look.name, Role::text, room - 8);
        const int w = width_of(shown, Role::text) + 16;
        c.fill({10, 77, w, 28}, tx_bg, theme().tag_corner);
        c.words(shown, Role::text, tx_text, 10 + float(w) / 2, middle, {Side::middle});
    } else if (look.detail.empty()) {
        c.words(look.name, Role::text, look.left == band ? accent : text_value, 18, middle,
                {Side::left, room});
    } else {
        c.words(look.name, Role::text, look.left == band ? accent : text_value, 18, 83, {Side::left, room});
        c.words(look.detail, Role::small, text_dim, 18, 106 - float(capitals_of(Role::small)) / 2,
                {Side::left, room});
    }
}

constexpr int speed_x = 78, bars_x = 154, bar_step = 7, bar_count = 15,
              bars_end = bars_x + bar_step * bar_count;

// Only beside a band's name. A station's matters more, and hides what it needs the room of.
static void draw_morse(Canvas& c, const BarLook& look, int room) {
    const auto& morse = look.morse;
    const int name_ends =
        18 + std::max(width_of(look.name, Role::text), width_of(look.detail, Role::small)) + 10;
    if (look.left == BarLook::Left::sending) return;
    const std::string speed = std::to_string(morse.wpm) + " ", unit = tr("wpm");
    const int number_wide = width_of(speed, Role::text);
    const int begins = std::min(speed_x, bars_x - 10 - number_wide - width_of(unit, Role::text));
    if (morse.wpm > 0 && look.left == BarLook::Left::band && name_ends <= begins) {
        c.words(speed, Role::text, text_value, float(begins), middle);
        c.words(unit, Role::text, text_dim, float(begins + number_wide), middle);
    }
    if (!morse.bars || name_ends > bars_x || bars_end > 18 + room) return;
    const bool one_bit = theme().one_bit;
    constexpr std::array heights{31, 21, 16, 12, 10, 9, 8, 7};
    for (int i = 0; i < bar_count; ++i) {
        const int away = std::abs(i - bar_count / 2), high = heights[size_t(away)], x = bars_x + i * bar_step;
        const Box box{x, 108 - high, 4, high};
        if (one_bit)
            c.fill(i == morse.lit ? box : Box{x + 1, box.y, 1, high}, text);
        else
            c.fill(box, icon_off, 1);
        if (one_bit || i != morse.lit) continue;
        c.fill(box, away <= 1 ? accent : away == 2 ? warn : err, 1, morse.light);
    }
}

// Every tag is a box, lit or not, so that the gaps between them are always the same and nothing moves when
// one is switched on or off. From right to left.
static void draw_small(Canvas& c, const BarLook& look) {
    using enum BarLook::Small::Is;
    // Above the callsign and the grid square, or in the middle when there is neither.
    const int y = look.call.empty() && look.grid.empty() ? 82 : 72;
    const float middle = float(y) + 8.5f;
    int right = 782;
    for (const auto& small : look.small) {
        if (small.is == recording) {  // the same dot as on the Record button
            c.dot(float(right - 8), middle, 5, err);
            right -= 16;
            continue;
        }
        const int w = width_of(small.text, Role::tag) + 6;
        const Box box{right - w, y, w, 17};
        if (small.is == off)
            c.plate(box, Plate::tag);
        else
            c.fill(box, small.is == red ? tx_bg : small.is == warning ? warn : sel_bg, theme().tag_corner);
        c.words(small.text, Role::tag,
                small.is == off       ? pill_off_text
                : small.is == red     ? tx_text
                : small.is == warning ? bg
                                      : sel_text,
                float(right) - float(w) / 2, middle, {Side::middle});
        right = box.x - 4;
    }
}

static void draw_bar(Canvas& c, const BarLook& look) {
    c.plate(c.box, Plate::bar);
    const int dial = right_of_dial - width_of_dial(look.dial);
    int room = dial - 12 - 18;
    if (look.locked) {
        const std::string lock = tr("LOCK");
        const int w = width_of(lock, Role::tag) + 6;
        c.fill({dial - 12 - w, 82, w, 18}, sel_bg, theme().tag_corner);
        c.words(lock, Role::tag, sel_text, float(dial - 12) - float(w) / 2, middle, {Side::middle});
        room -= w + 12;
    }
    draw_left(c, look, room);
    draw_morse(c, look, room);

    const auto begins = c.digits(look.dial, Role::number, theme().number, freq, right_of_dial, middle);
    const int step = int(look.dial.size()) - 1 - look.step_digit;
    if (look.step_digit >= 0 && step >= 0)
        c.fill({begins[size_t(step)] + 1, 104, theme().number.digit - 2, 2}, freq_step);

    const Box mode{465, 77, std::max(55, 11 * int(look.mode.size()) + 22), 28};
    if (!look.mode.empty()) {
        c.plate(mode, Plate::mode);
        c.words(look.mode, Role::text, mode_text, float(mode.x) + float(mode.w) / 2, middle, {Side::middle});
    }
    c.words(look.grid, Role::call, text, 782, 100, {Side::right});
    // A callsign ends at 706 whatever the grid square's length, and goes to the right edge when there is
    // none.
    const int right = look.grid.empty() ? 782 : 706, most = std::min(176, right - mode.x - mode.w - 12);
    c.words(look.call, Role::call, text, float(right), 100,
            {Side::right, most, spacing_to_fit(look.call, Role::call, most)});
    draw_small(c, look);
}

FrequencyBar::FrequencyBar(lv_obj_t* parent) : Drawn(parent, {2, 66, 796, 50}, draw_bar) {}

void FrequencyBar::show(BarLook next) {
    BarLook& now = change();
    if (next == now) return;
    const std::string was = now.dial;
    now.dial = next.dial;
    const bool only_the_dial = next == now;
    now = std::move(next);
    if (!only_the_dial || was.size() != now.dial.size()) return redraw();
    int right = right_of_dial;
    for (size_t i = was.size(); i-- > 0;) {
        const int w = now.dial[i] == '.' ? theme().number.dot : theme().number.digit;
        right -= w;
        if (was[i] != now.dial[i]) redraw({right, 72, w, 38});
    }
}
}  // namespace ox
