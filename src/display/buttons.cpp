#include "buttons.hpp"

#include <algorithm>
#include <utility>

#include "words.hpp"

namespace ox {
using enum Colour;

Button::Button(std::string name, std::string value, Does press, Does hold)
    : stops(name == tr("Stop")), press(std::move(press)), hold(std::move(hold)) {
    this->name = std::move(name);
    this->value = std::move(value);
}

Button::Button(std::string name, bool on, Does press)
    : Button(std::move(name), tr(on ? "On" : "Off"), std::move(press)) {
    if (!on) is = Is::off;
}

void put_in_the_middle(Buttons& buttons, Button choice) {
    if (std::all_of(buttons.begin(), buttons.end(), [](const Button& one) { return one.name.empty(); })) {
        buttons[0] = std::move(choice);
        return;
    }
    for (const size_t i : {2, 3, 4, 1, 0}) {
        if (!buttons[i].name.empty()) continue;
        buttons[i] = std::move(buttons[2]);
        buttons[2] = std::move(choice);
        return;
    }
}

static int fit(Canvas& c, const std::string& words, Role role, Colour with, float x, float middle, Side side,
               int most) {
    return c.words(words, role, with, x, middle, {side, most, spacing_to_fit(words, role, most)});
}

void draw_button(Canvas& c, const ButtonLook& look) {
    using enum ButtonLook::Is;
    const bool lit = look.is == chosen || (look.pressed && look.is != blocked && look.is != danger);
    const bool red = look.is == danger;
    c.plate(c.box, red                  ? Plate::button_red
                   : lit                ? Plate::button_on
                   : look.is == blocked ? Plate::button_off
                                        : Plate::button);
    if (look.is == waits) c.frame(c.box, err, 2, theme().button_corner);
    if (look.filled > 0)  // under the words, which can't be read on it
        c.fill({c.box.x + 2, c.box.y + c.box.h - 9, (c.box.w - 4) * look.filled / 1000, 6}, tx_text,
               theme().button_corner);
    if (look.name.empty()) return;
    const Colour first = red ? tx_text : lit ? sel_text : look.is == blocked ? btn_off_text : text_soft;
    const Colour second = red                  ? tx_text
                          : lit                ? sel_text
                          : look.is == blocked ? btn_off_text
                          : look.is == off     ? text_mute
                                               : text_value;
    const float middle = float(c.box.x) + float(c.box.w) / 2;
    const int most = theme().one_bit ? 152 : 150;  // letters can't stand as close there
    if (look.icon != Icon::none) {
        // The icon and its words stand in the middle together, without the empty dots after the last letter.
        const int before = width_of(look.icon) + 9, empty = 2;
        const int x = int(middle - float(before + width_of(look.name, Role::button) - empty) / 2);
        c.icon(look.icon, lit ? sel_text : text_mute, float(x), 453, Side::left);
        const int wide =
            fit(c, look.name, Role::button, first, float(x + before), 453, Side::left, most - before);
        if (look.news) c.dot(float(x + before + wide + 9), 446, 4, lit ? sel_text : info);
    } else if (look.value.empty()) {
        fit(c, look.name, Role::button, first, middle, 453, Side::middle, most);
    } else {
        fit(c, look.name, Role::button, first, middle, 443, Side::middle, most);
        const float aside = look.runs ? 8 : 0;  // the dot and its words stand in the middle together
        const int wide =
            fit(c, look.value, Role::text, second, middle + aside, 463, Side::middle, most - 2 * int(aside));
        if (look.runs)
            c.dot(middle + aside - float(wide) / 2 - 11, 463, 5, lit && theme().one_bit ? sel_text : err);
    }
    if (look.is == blocked) c.pale({c.box.x + 1, c.box.y + 1, c.box.w - 2, c.box.h - 2});
}
}  // namespace ox
