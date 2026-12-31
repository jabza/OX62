#include "morse_box.hpp"

#include <algorithm>

namespace ox {
constexpr int inside = 12, above = 3, row_high = 32, rows_seen = 3;

namespace {
struct Letters {
    std::string text;
    std::vector<Colour> with;  // of each
};

Letters letters_of(const json& line) {
    Letters out{field(line, "text", ""), {}};
    if (out.text.empty()) return out;
    // One byte is one letter in all that is counted here.
    for (char& letter : out.text)
        if (letter < ' ' || letter > '~') letter = '?';
    const size_t all = out.text.size(), sure = std::min(field(line, "sure", size_t(0)), all);
    out.with.assign(all, Colour::text_mute);
    // What you key yourself looks as it does in Chat.
    if (field(line, "yours", false)) {
        std::fill_n(out.with.begin(), sure, Colour::warn);
        out.text.insert(0, "> ");
        out.with.insert(out.with.begin(), 2, Colour::warn);
        return out;
    }
    std::fill_n(out.with.begin(), sure, Colour::text_value);
    const json& calls = field(line, "calls");
    if (!calls.is_array()) return out;
    for (const json& call : calls) {
        if (!call.is_array() || call.size() != 2 || !call[0].is_number_unsigned() ||
            !call[1].is_number_unsigned())
            continue;
        const size_t from = std::min(call[0].get<size_t>(), sure);
        std::fill_n(out.with.begin() + long(from), std::min(call[1].get<size_t>(), sure - from),
                    Colour::accent);
    }
    return out;
}

// Where the row that begins at from ends.
size_t end_of_row(const std::string& text, size_t from, int width) {
    size_t end = from;
    while (end < text.size()) {
        const size_t next = std::min(text.find(' ', end + 1), text.size());
        if (width_of(std::string_view(text).substr(from, next - from), Role::read) > width) break;
        end = next;
    }
    if (end > from) return end;
    // One word that is wider than the box.
    while (end < text.size() &&
           width_of(std::string_view(text).substr(from, end + 1 - from), Role::read) <= width)
        ++end;
    return std::max(end, from + 1);
}
}  // namespace

std::vector<TextLine> morse_rows(const json& reading, int width) {
    std::vector<TextLine> rows;
    const json& lines = field(reading, "lines");
    if (!lines.is_array()) return rows;
    for (const json& line : lines) {
        const auto [text, with] = letters_of(line);
        for (size_t from = 0; from < text.size();) {
            if (text[from] == ' ') {
                ++from;
                continue;
            }
            const size_t end = end_of_row(text, from, width);
            auto& row = rows.emplace_back();
            for (size_t at = from; at < end;) {
                size_t to = at;
                while (to < end && (with[to] == with[at] || text[to] == ' ')) ++to;
                row.push_back({width_of(std::string_view(text).substr(from, at - from), Role::read),
                               text.substr(at, to - at), with[at]});
                at = to;
            }
            from = end;
        }
    }
    return rows;
}

void MorseBox::draw_ground(Canvas& c, const Ground&) {
    c.fill(c.box, Colour::dialog, theme().panel_corner, theme().one_bit ? 100 : 90);
    c.frame(c.box, Colour::control_border, 1, theme().panel_corner);
}

static Box text_box(Box box) {
    return {box.x + inside, box.y + above, box.w - 2 * inside, rows_seen * row_high};
}

constexpr Box usual{180, 318, 614, MorseBox::high};

MorseBox::MorseBox(lv_obj_t* parent)
    : ground_(parent, usual, draw_ground), text_(parent, text_box(usual), row_high, Role::read) {
    show({}, 0, 0, 0);
}

void MorseBox::show(const json& reading, int left, int right, int top) {
    const Box box{left, top, right - left, high};
    auto rows =
        field(reading, "live", false) ? morse_rows(reading, text_box(box).w) : std::vector<TextLine>();
    there_ = !rows.empty();
    ground_.hide(!there_);
    text_.hide(!there_);
    if (there_) {
        ground_.place(box);
        text_.place(text_box(box));
    }
    text_.show(std::move(rows));
}
}  // namespace ox
