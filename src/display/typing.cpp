#include "typing.hpp"

#include <string_view>

#include "letters.hpp"
#include "moment.hpp"
#include "words.hpp"

namespace ox {
using enum Colour;

bool blinking() {
    return now_ms() / 500 % 2 == 0;
}

void draw_text_box(Canvas& c, const TextLook& look) {
    const int corner = theme().row_corner;
    c.fill(c.box, bg, corner);
    c.frame(c.box, look.wrong ? err : control_border, 2, corner);
    const float middle = float(c.box.y) + float(c.box.h) / 2;
    const int left = c.box.x + 20, room = c.box.w - 40 - 6;
    constexpr int spacing = 3;
    int end = left;
    if (!look.text.empty()) {
        // Of a text that's too long the place of the cursor stays in sight: the next letter comes there.
        const size_t cursor = place_of_letter(look.text, letters_in(look.text) - look.behind);
        std::string shown = look.text.substr(0, cursor);
        if (width_of(shown, Role::big, spacing) > room) {
            do {
                take_letter(shown);
            } while (width_of("…" + shown, Role::big, spacing) > room);
            shown = "…" + shown;
        }
        const Lettering how{Side::left, 0, spacing};
        if (!shown.empty()) end += c.words(shown, Role::big, text_value, float(left), middle, how) + spacing;
        if (look.behind)
            c.words(std::string_view(look.text).substr(cursor), Role::big, text_value, float(end), middle,
                    {Side::left, left + room - end + 6, spacing});
        if (look.behind) end -= shown.empty() ? 5 : spacing;  // in the gap before the next letter
    } else {
        c.words(look.hint, Role::list, text_mute, float(left) + 8, middle, {Side::left, room});
    }
    if (look.cursor) c.fill({end, int(middle) - 15, 3, 30}, accent);
}

void draw_real_keyboard(Canvas& c, const RealKeyboardLook& look) {
    const auto line = [&c](const std::string& words, Colour with, int y) {
        c.words(words, Role::small, with, float(c.box.x), float(c.box.y + y), {Side::left, c.box.w});
    };
    line(tr("Type on your keyboard. Enter is {1}, Esc is {2}", {look.enter, look.escape}), text, 13);
    line(tr("Turn the double knob to type on the screen instead"), text_dim, 39);
}

void draw_steps(Canvas& c, const StepsLook& look) {
    for (int i = 0; i < look.count; ++i) {
        const Box mark{c.box.x + c.box.w - 34 - 44 * (look.count - 1 - i), c.box.y, 34, 6};
        c.fill(mark, i == look.now ? accent : i < look.now ? control_border : track, 3);
        if (theme().one_bit) c.frame(mark, text);
    }
}
}  // namespace ox
