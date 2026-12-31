#include "growing_text.hpp"

#include <algorithm>
#include <utility>

namespace ox {
GrowingText::GrowingText(lv_obj_t* parent, Box box, int line_high, Role role)
    : line_high_(line_high),
      lines_seen_(box.h / line_high),
      role_(role),
      glide_([this] { draw(); }),
      shown_(parent, box, draw_text) {}

static std::string words_of(const TextLine& line) {
    std::string out;
    for (const TextPiece& piece : line) out += piece.text;
    return out;
}

// How many lines have come in below, or -1 when it's another text. Lines have no name, so it's found by what
// was in the box, all but the last of them, which grows. The oldest lines may have been dropped meanwhile.
int GrowingText::lines_further(const std::vector<TextLine>& now) const {
    const int seen = std::min(int(lines_.size()), lines_seen_), before = int(lines_.size()) - seen;
    const int first = std::max(int(now.size()) - lines_seen_, 0);
    for (int further = 0; further <= std::min(first, lines_seen_); ++further) {
        const int from = first - further;
        bool same = seen > 0;
        for (int i = 0; same && i + 1 < seen; ++i)
            same = from + i < int(now.size()) &&
                   words_of(lines_[size_t(before + i)]) == words_of(now[size_t(from + i)]);
        if (same) return further;
    }
    return -1;
}

void GrowingText::show(std::vector<TextLine> lines) {
    const int further = lines_further(lines);
    lines_ = std::move(lines);
    if (further != 0) {
        way_ = further > 0 ? glide_.left(way_) + further * line_high_ : 0;
        glide_.start(way_ <= lines_seen_ * line_high_ ? way_ : 0);
    }
    draw();
}

void GrowingText::draw() {
    const int down = glide_.left(way_), first = std::max(int(lines_.size()) - lines_seen_, 0);
    const int from =
        std::max(first - (down + line_high_ - 1) / line_high_, 0);  // also those on their way out
    shown_.show(
        {{lines_.begin() + from, lines_.end()}, down - (first - from) * line_high_, line_high_, role_});
}

void GrowingText::draw_text(Canvas& c, const Look& look) {
    int y = c.box.y + look.top;
    for (const TextLine& line : look.lines) {
        for (const TextPiece& piece : line) {
            const int x = c.box.x + piece.x;
            const int w =
                c.words(piece.text, look.role, piece.with, float(x), float(y) + float(look.line_high) / 2);
            if (piece.with == Colour::text_mute) c.pale({x, y, w, look.line_high});
        }
        y += look.line_high;
    }
}
}  // namespace ox
