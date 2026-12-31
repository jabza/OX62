#pragma once
// The box for typed text, what stands under it while a real keyboard does the typing, and the marks that say
// how many steps there are.
#include <string>

#include "draw.hpp"

namespace ox {
struct TextLook {
    std::string text;
    std::string hint;    // in place of the text while there is none
    bool cursor = true;  // it blinks: see blinking()
    bool wrong = false;
    int behind = 0;  // letters after the cursor
    bool operator==(const TextLook&) const = default;
};
constexpr int text_height = 52;
void draw_text_box(Canvas& canvas, const TextLook& look);
bool blinking();  // half a second on, half off

// In place of the keys on the screen.
struct RealKeyboardLook {
    std::string enter, escape;  // what these two do there
    bool operator==(const RealKeyboardLook&) const = default;
};
constexpr int real_keyboard_height = 52;
void draw_real_keyboard(Canvas& canvas, const RealKeyboardLook& look);

struct StepsLook {
    int count = 0, now = 0;
    bool operator==(const StepsLook&) const = default;
};
constexpr Box steps_box{500, 34, 268, 6};  // the last mark ends at its right side
void draw_steps(Canvas& canvas, const StepsLook& look);
}  // namespace ox
