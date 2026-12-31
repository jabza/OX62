#pragma once
// What goes over a picture before it is sent, and the test card.
#include <string>

#include "raster.hpp"

namespace ox::digital {
// White with a dark edge, so it can be read on anything. Capitals, digits and - . / ?, and smaller when it
// would be too wide.
enum class Corner { top_left, bottom_right };
void draw_words(Raster& picture, const std::string& words, Corner corner);

// Eight colours, a scale from black to white, and fine lines: what shows whether a picture came well.
Raster test_card(int w, int h);
}  // namespace ox::digital
