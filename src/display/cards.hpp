#pragma once
// What lies over a screen: a message that goes away by itself, and a card that has to be answered.
#include <string>
#include <vector>

#include "draw.hpp"

namespace ox {
struct MessageLook {
    std::string text;
    enum class Kind { ok, info, warn, err } kind = Kind::ok;
    bool operator==(const MessageLook&) const = default;
};
void draw_message(Canvas& canvas, const MessageLook& look);
// Its place: as wide as its words, with its lower edge at foot.
Box message_box(const MessageLook& look, int foot);
bool two_lines(const MessageLook& look);

struct CardLook {
    std::string title;               // "Delete Shannon Volmet?"
    std::string code;                // six digits, shown large
    std::vector<std::string> lines;  // each one paragraph, four lines of 48 letters in all
    struct Fact {
        std::string name, value;
        bool warn = false;
        bool operator==(const Fact&) const = default;
    };
    std::vector<Fact> facts;     // under the lines, up to six: a name at the left, its value at the right
    int progress = -1;           // thousandths; -1 for no bar
    std::string doing, how_far;  // under the bar: "Try 2 of 3" and "40%"
    bool operator==(const CardLook&) const = default;
};
// The veil over what it's drawn on, Screen::own_box(), and the card in the middle.
void draw_card(Canvas& canvas, const CardLook& look);
void draw_veil(Canvas& canvas);
// The whole screen, with only this in the middle: "Switching off..."
void draw_curtain(Canvas& canvas, const std::string& words);
}  // namespace ox
