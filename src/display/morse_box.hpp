#pragma once
// The words of the station you're tuned to, while it sends Morse, and what you answer with your key: three
// lines that fill from the top and then move up. The Morse service decides when there is something to read.
#include <optional>
#include <vector>

#include "growing_text.hpp"
#include "services.hpp"

namespace ox {
// All rows, with only whole words in each: text that grows at its end never changes the rows before.
std::vector<TextLine> morse_rows(const json& reading, int width);

class MorseBox {
public:
    static constexpr int high = 102;
    explicit MorseBox(lv_obj_t* parent);
    void show(const json& reading, int left, int right,
              int top);  // Morse's "reading". Nobody is read: no box
    // Where it begins, from the top of the screen. Nothing while it isn't there.
    std::optional<int> top() const { return there_ ? std::optional(ground_.box().y) : std::nullopt; }

private:
    struct Ground {
        bool operator==(const Ground&) const = default;
    };
    static void draw_ground(Canvas& canvas, const Ground&);

    Drawn<Ground> ground_;
    GrowingText text_;
    bool there_ = false;
};
}  // namespace ox
