#include "dead_keys.hpp"

#include <string_view>
#include <utility>

namespace ox {
static xkb_keysym_t named(const std::string& name) {
    return xkb_keysym_from_name(name.c_str(), XKB_KEYSYM_NO_FLAGS);
}

std::vector<xkb_keysym_t> DeadKeys::strike(xkb_keysym_t key) {
    // Shift for the next letter, and its like.
    if ((key >= XKB_KEY_Shift_L && key <= XKB_KEY_Hyper_R) ||
        (key >= XKB_KEY_ISO_Lock && key <= XKB_KEY_ISO_Level5_Lock))
        return {key};
    char text[64] = "";
    xkb_keysym_get_name(key, text, sizeof text);
    const std::string_view name = text;
    const bool dead = name.starts_with("dead_");
    const std::string before = std::exchange(waiting_, dead ? name.substr(5) : "");
    if (before.empty()) return dead ? std::vector<xkb_keysym_t>{} : std::vector{key};

    // The names go together as the keys do: "e" and "circumflex" are "ecircumflex".
    if (const xkb_keysym_t both = name.size() == 1 ? named(text + before) : XKB_KEY_NoSymbol) return {both};
    const xkb_keysym_t sign = named(before == "circumflex" ? "asciicircum"
                                    : before == "tilde"    ? "asciitilde"
                                                           : before);
    if (waiting_ == before) waiting_.clear();  // twice the same is the sign, once
    if (key == XKB_KEY_space || dead) return {sign};
    return {sign, key};
}
}  // namespace ox
