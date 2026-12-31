#pragma once
// What the keyboard and the town search have around their box: a title and a line of help.
#include <string>

#include "../draw.hpp"

namespace ox {
struct TextGroundLook {
    std::string title, help;
    bool operator==(const TextGroundLook&) const = default;
};
constexpr Box text_ground{2, 66, 796, 358};
void draw_text_ground(Canvas& canvas, const TextGroundLook& look);
}  // namespace ox
