#include "around_text.hpp"

namespace ox {
void draw_text_ground(Canvas& c, const TextGroundLook& look) {
    c.fill(c.box, Colour::dialog, theme().panel_corner);
    c.frame(c.box, Colour::strip_border, 1, theme().panel_corner);
    const int help = width_of(look.help, Role::small);
    c.words(look.title, Role::text, Colour::text_value, 32, 91, {Side::left, 736 - help - 20});
    c.words(look.help, Role::small, Colour::text_dim, 768, 91, {Side::right});
}
}  // namespace ox
