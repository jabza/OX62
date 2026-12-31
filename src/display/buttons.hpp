#pragma once
// The five buttons along the bottom.
#include <array>
#include <functional>
#include <string>

#include "draw.hpp"
#include "keys.hpp"

namespace ox {
struct ButtonLook {
    std::string name,
        value;  // without a value the name stands in the middle; without a name the button is empty
    enum class Is {
        plain,
        off,      // what it switches is off
        chosen,   // an open tab
        blocked,  // can't be used now: a press says why_not
        danger,   // sends or deletes
        waits,    // sends again in a moment, unless it's pressed
    } is = Is::plain;
    Icon icon = Icon::none;
    bool pressed = false;
    bool news = false;  // a dot after its name
    bool runs = false;  // a red dot before its value: it's recording
    int filled = 0;     // thousandths, while it's held down for something that can't be undone
    bool operator==(const ButtonLook&) const = default;
};
void draw_button(Canvas& canvas, const ButtonLook& look);

struct Button : ButtonLook {
    using Does = std::function<void(const Press&)>;
    Button() = default;  // an empty one
    Button(std::string name, std::string value, Does press, Does hold = {});
    // Without this one, a plain "..." would go to the switch below.
    Button(std::string name, const char* value, Does press, Does hold = {})
        : Button(std::move(name), std::string(value), std::move(press), std::move(hold)) {}
    // One that only switches something: "On" or "Off" is its value.
    Button(std::string name, bool on, Does press);
    Button& looks(Is how) {
        is = how;
        return *this;
    }
    Button& cannot(std::string why) {  // now, and a press says why
        why_not = std::move(why);
        return looks(Is::blocked);
    }

    // What is on the air, or will be again in a moment, ends with it.
    bool stops_sending() const { return stops && (is == Is::danger || is == Is::waits); }

    std::string why_not;
    // It stops something: it works while the buttons are locked, and as soon as your finger comes down. One
    // that is called Stop does so by itself.
    bool stops = false;
    bool holds_anyway = false;  // holding it opens something also while a press can't do anything
    Does press, hold;
};
using Buttons = std::array<Button, 5>;
// The middle button is for what a press of the double knob does, where one of the five is free. What was
// there takes the free place. When it's the only one of the screen it's on the left.
void put_in_the_middle(Buttons& buttons, Button choice);
constexpr Box button_box(int n) {  // 0 to 4
    return {2 + 160 * n, 428, 156, 50};
}
}  // namespace ox
