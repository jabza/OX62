#include "top.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "words.hpp"

namespace ox {
using enum Colour;

void draw_status(Canvas& c, const StatusLook& look) {
    c.plate(c.box, Plate::panel);
    constexpr std::array<uint32_t, 6> symbols = {0xF1EB, 0xF293, 0xF001, 0xF11C, 0xF7C0, 0xF544};
    for (int i = 0; i < 6; ++i) {
        const auto& tag = look.tags[size_t(i)];
        // Five from the panel's edges, and four apart.
        const Box box{7 + 59 * i, 7, 55, 21};
        c.plate(box, tag.on ? Plate::tag_on : Plate::tag);
        c.words(tag.text, Role::tag, tag.on ? pill_text : pill_off_text, float(box.x) + 27.5f, 17.5f,
                {Side::middle, box.w - 4});
        const bool lit = look.icons[size_t(i)];
        const uint32_t symbol = i == 0 && look.cable ? 0xF1E6 : symbols[size_t(i)];
        c.symbol(symbol, Role::symbol, lit ? icon_on : icon_off, 34.5f + float(59 * i), 47);
        if (!lit) c.pale({box.x + 6, 34, 43, 27});
    }
}

// ---- the signal

// They fill the meter from edge to edge, and S9 is where one ends.
constexpr int blocks = 34, below_s9 = 24, first_block = 378;
constexpr float s9 = float(below_s9) / blocks;

int signal_place(double dbm) {
    // S9 is -73 dBm and one S unit is 6 dB. Seven tenths of the scale are below it and three are for the 40
    // dB above.
    const double over = std::isfinite(dbm) ? dbm + 73 : -200;
    const double at = over < 0 ? s9 * (1 + over / 48) : s9 + (1 - s9) * over / 40;
    return int(std::lround(1000 * std::clamp(at, 0., 1.)));
}
static int block_at(int place) {
    return place * blocks / 1000;
}

// The needle's dial. Its middle is far below the panel, which makes the scale nearly flat.
constexpr int dial_x = 496, dial_y = 197, dial_radius = 172;
constexpr float lean = 34;  // the most at which the mark of the peak is whole
struct Spot {
    float x, y;
};
static Spot on_dial(float at, float radius) {
    const float angle = (2 * lean * at - lean) * std::numbers::pi_v<float> / 180;
    return {dial_x + radius * std::sin(angle), dial_y - radius * std::cos(angle)};
}

static void draw_bars(Canvas& c, const SignalLook& look) {
    c.frame({376, 27, 240, 18}, meter_weak);
    const Rgb first = colour(meter_first), last = colour(meter_last);
    const int lit = int(std::lround(float(look.now) * blocks / 1000)),
              peak = look.peak < 0 ? -1 : block_at(look.peak);
    for (int i = 0; i < blocks; ++i) {
        const Box block{first_block + 7 * i, 29, 5, 14};
        if (i < lit) {
            const float up = std::min(float(i) / below_s9, 1.f);
            Rgb mixed = 0;
            for (const int shift : {16, 8, 0})
                mixed |=
                    Rgb(std::lround(float(first >> shift & 255) * (1 - up) + float(last >> shift & 255) * up))
                    << shift;
            c.fill(block, i == lit - 1 ? colour(meter_tip) : i >= below_s9 ? colour(meter_over) : mixed);
        } else if (i == peak) {
            c.fill(block, meter_peak);
        } else if (theme().one_bit) {
            c.fill({block.x, 42, 5, 1}, text);
        } else {
            c.fill(block, meter_unlit);
        }
    }
    constexpr struct {
        const char* text;
        int x;
        Side side = Side::middle;
    } marks[] = {{"1", 376, Side::left},   {"3", 420}, {"5", 462}, {"7", 504}, {"9", 546}, {"+20", 578},
                 {"+40", 616, Side::right}};
    for (const auto& mark : marks)
        c.words(mark.text, Role::scale, mark.text[0] == '+' ? meter_over : text_dim, float(mark.x), 53,
                {mark.side});
}

static void draw_needle(Canvas& c, const SignalLook& look) {
    const bool one_bit = theme().one_bit;
    const Colour base = one_bit ? text : meter_last;
    const auto line = [&](float at, float inner, float outer, int width, Colour with) {
        const Spot a = on_dial(at, inner), b = on_dial(at, outer);
        c.line(a.x, a.y, b.x, b.y, with, width);
    };
    const auto number = [&](float at, float radius, const char* name, Colour with) {
        const Spot p = on_dial(at, radius);
        c.words(name, Role::scale, with, p.x, p.y, {Side::middle});
    };
    c.arc(dial_x, dial_y, dial_radius + 1, 2, 270 - lean, 270 - lean + 2 * lean * s9, base);
    c.arc(dial_x, dial_y, dial_radius + 3, 4, 270 - lean + 2 * lean * s9, 270 + lean, needle_over);
    constexpr const char* names[] = {"1", "3", "5", "7", "9"};
    for (int i = 0; i <= 8; ++i) {
        const float at = s9 * float(i) / 8;
        line(at, i % 2 ? 167 : 164, 172, i % 2 ? 1 : 2, base);
        if (i % 2 == 0) number(at, 182, names[i / 2], text_dim);
    }
    for (int i = 1; i <= 4; ++i) {
        const float at = s9 + (1 - s9) * float(i) / 4;
        line(at, i % 2 ? 167 : 164, 175, i % 2 ? 1 : 2, needle_over);
        if (i % 2 == 0) number(at, i == 2 ? 185 : 188, i == 2 ? "+20" : "+40", needle_over);
    }
    if (look.peak >= 0) {
        const float at = float(look.peak) / 1000;
        const auto mark = [&](float tip, float half, float high, Colour with) {
            lv_point_t corners[3];
            for (int i = 0; i < 3; ++i) {
                const Spot p = on_dial(at + (i == 0 ? 0 : i == 1 ? -half : half), i ? tip - high : tip);
                corners[i] = {int32_t(std::lround(p.x)), int32_t(std::lround(p.y))};
            }
            c.triangle(corners, with);
        };
        // With no colours it would be lost among the lines of the scale without paper around it.
        if (one_bit) mark(174, .045f, 13, bar_grad);
        mark(171, .024f, 8, meter_peak);
    }
    const float now = float(look.now) / 1000;
    if (!one_bit) line(now, 112, 175, 5, bar_grad);  // so that the arc doesn't run into it
    line(now, 112, 175, one_bit ? 3 : 2, meter_tip);
    c.fill({366, 63, 260, 1}, bar_border);  // the panel's edge goes over the needle's foot
}

static void draw_two_rows(Canvas& c, const SignalLook& look) {
    const auto row = [&](float middle, const char* name, const std::string& value, double lit, bool watts) {
        c.words(name, Role::tag, text_head, 376, middle);
        c.words(value, Role::tag, text_value, 616, middle, {Side::right});
        const int top = int(middle - 8.5f);
        c.frame({438, top, 114, 18}, meter_weak);
        for (int k = 0; k < 16; ++k) {
            const Box block{440 + 7 * k, top + 2, 5, 14};
            const double swr = 1 + k * .25;
            if (k < std::lround(lit))
                c.fill(block, watts || swr < 2 ? meter_last : swr < 3 ? warn : err);
            else if (theme().one_bit)
                c.fill({block.x, block.y + 13, 5, 1}, text);
            else
                c.fill(block, meter_unlit);
        }
    };
    row(19.5f, tr("POWER").c_str(), number(look.watts, 1) + " W", look.watts / .5, true);
    row(46.5f, tr("SWR").c_str(), number(look.swr, 1), (look.swr - 1) / .25 + 1, false);
}

static void draw_signal(Canvas& c, const SignalLook& look) {
    const bool sending = look.style == SignalLook::Style::sending;
    c.plate(c.box, sending ? Plate::panel_sending : Plate::panel);
    if (sending) return draw_two_rows(c, look);
    c.words(tr("SIGNAL"), Role::tag, text_head, 376, 13.5f);
    c.words(look.value, Role::tag, text_value, 616, 13.5f, {Side::right});
    if (look.style == SignalLook::Style::bars)
        draw_bars(c, look);
    else
        draw_needle(c, look);
}

SignalPanel::SignalPanel(lv_obj_t* parent) : Drawn(parent, {365, 2, 262, 62}, draw_signal) {}

void SignalPanel::show(SignalLook next) {
    SignalLook& now = change();
    if (next == now) return;
    const SignalLook was = std::exchange(now, std::move(next));
    if (was.style != now.style || now.style == SignalLook::Style::sending) return redraw();
    if (was.value != now.value) redraw({530, 5, 92, 18});
    if (now.style == SignalLook::Style::bars) {
        const auto [from, to] = std::minmax({was.now, now.now});
        if (was.now != now.now)
            redraw({first_block + 7 * (from * blocks / 1000 - 1), 29, 7 * ((to - from) * blocks / 1000 + 3),
                    14});
        for (const int peak : {was.peak, now.peak})
            if (was.peak != now.peak && peak >= 0) redraw({first_block + 7 * block_at(peak), 29, 5, 14});
        return;
    }
    // The needle leans at most 34 degrees, so the strip it leaves or enters is narrow.
    const auto strip = [&](int place) {
        const Spot top = on_dial(float(place) / 1000, 178), foot = on_dial(float(place) / 1000, 112);
        const int left = int(std::min(top.x, foot.x)) - 5, right = int(std::max(top.x, foot.x)) + 6;
        redraw({left, int(top.y) - 3, right - left, 64 - int(top.y) + 3});
    };
    if (was.now != now.now) strip(was.now), strip(now.now);
    if (was.peak != now.peak) {
        if (was.peak >= 0) strip(was.peak);
        if (now.peak >= 0) strip(now.peak);
    }
}

// ---- the battery and the clock

static void draw_clock(Canvas& c, const ClockLook& look) {
    using enum ClockLook::Power;
    c.plate(c.box, Plate::panel);
    const Colour with = look.power == low ? err : look.power == not_sure_yet ? btn_off_text : text_soft;
    // The battery and its words stand in the middle together, like the clock below them.
    const bool bolt = look.power == plugged_in;
    const int symbol = bolt ? 11 : 22, gap = 7, most = 156 - symbol - gap;
    const int spacing = spacing_to_fit(look.battery, Role::text, most);
    const int x = 714 - (symbol + gap + std::min(width_of(look.battery, Role::text, spacing), most)) / 2;
    if (bolt) {
        c.symbol(0xF0E7, Role::bolt, with, float(x) + 5.5f, 16);
    } else {
        c.frame({x, 10, 20, 12}, with, 2);
        c.fill({x + 20, 13, 2, 6}, with);
        c.fill({x + 3, 13, int(std::lround(14 * std::clamp(look.full, 0, 100) / 100.)), 6}, with);
    }
    c.words(look.battery, Role::text, with, float(x + symbol + gap), 16, {Side::left, most, spacing});
    if (look.power == not_sure_yet) c.pale({632, 8, 164, 17});

    // The seconds are smaller letters of the same line, so the two share the line they stand on, not a
    // middle.
    const int wide = width_of(look.time, Role::clock), small = width_of(look.seconds, Role::seconds);
    const int left = 714 - (wide + small) / 2;
    c.words(look.time, Role::clock, text, float(left), 56 - float(capitals_of(Role::clock)) / 2);
    c.words(look.seconds, Role::seconds, text, float(left + wide),
            56 - float(capitals_of(Role::seconds)) / 2);
}

ClockPanel::ClockPanel(lv_obj_t* parent) : Drawn(parent, {630, 2, 168, 62}, draw_clock) {}

void ClockPanel::show(ClockLook next) {
    ClockLook& now = change();
    if (next == now) return;
    const ClockLook was = std::exchange(now, std::move(next));
    if (was.time.size() != now.time.size() || was.seconds.size() != now.seconds.size()) return redraw();
    if (was.time != now.time || was.seconds != now.seconds)
        redraw(was.time != now.time ? Box{636, 28, 156, 34} : Box{714, 28, 78, 34});
    if (was.battery != now.battery || was.full != now.full || was.power != now.power)
        redraw({632, 6, 164, 21});
}
}  // namespace ox
