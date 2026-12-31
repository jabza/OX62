#pragma once
// A line of small letters. One that's too long for its place moves slowly along, until its beginning is back.
#include <string>

#include "draw.hpp"

namespace ox {
struct MovingLook {
    std::string text;
    Colour with = Colour::text_dim;
    int gone = 0;  // how far it has moved
    bool operator==(const MovingLook&) const = default;
};

class MovingLine : public Drawn<MovingLook> {
public:
    // The second status line of an app's window, when no other place is given.
    explicit MovingLine(lv_obj_t* parent, Box box = {20, 401, 760, 21});
    void show(const std::string& text, Colour with = Colour::text_dim);  // from update()
    bool moves() const;                                                  // for the screen's own moves()

private:
    int width_ = 0;
    uint32_t since_ = 0, shown_at_ = 0;
};
}  // namespace ox
