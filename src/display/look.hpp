#pragma once
// One way for every part to look chosen, being changed or not to be used.
#include "draw.hpp"

namespace ox {
enum class Is {
    plain,
    chosen,
    changing,  // a turn of the inner ring changes it
    blocked,   // can't be used now, and a press says why
};
// What colour something has in a part that is chosen or blocked.
Colour on(Is is, Colour usual);
// The ground and the frame of a row, a tile or a key.
void ground(Canvas& canvas, Box box, Is is, int corner);
}  // namespace ox
