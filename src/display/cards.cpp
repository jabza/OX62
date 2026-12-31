#include "cards.hpp"

#include <algorithm>

namespace ox {
using enum Colour;
constexpr int widest = 528;  // a message

static std::vector<std::string> message_lines(const MessageLook& look) {
    constexpr int width = widest - 62 - 22;
    const std::string& text = look.text;
    // Two sentences that don't fit on one line get one each, where they do.
    if (const size_t end = text.find(". "); width_of(text, Role::text) > width && end != text.npos) {
        const std::string first = text.substr(0, end + 1), second = text.substr(end + 2);
        if (width_of(first, Role::text) <= width && width_of(second, Role::text) <= width)
            return {first, second};
    }
    return lines_of(text, Role::text, width, 2);
}

bool two_lines(const MessageLook& look) {
    return message_lines(look).size() > 1;
}

Box message_box(const MessageLook& look, int foot) {
    int wide = 0;
    const auto lines = message_lines(look);
    for (const auto& line : lines) wide = std::max(wide, width_of(line, Role::text));
    const int w = 62 + wide + 22, h = lines.size() > 1 ? 80 : 54;
    return {400 - w / 2, foot - h, w, h};
}

void draw_message(Canvas& c, const MessageLook& look) {
    using enum MessageLook::Kind;
    const int corner = theme().card_corner;
    c.fill(c.box, dialog, corner);
    c.frame(c.box, control_border, 1, corner);
    const float x = float(c.box.x), middle = float(c.box.y) + float(c.box.h) / 2;
    const auto [icon, with] = look.kind == ok     ? std::pair(Icon::ok, Colour::ok)
                              : look.kind == info ? std::pair(Icon::info, Colour::info)
                              : look.kind == warn ? std::pair(Icon::warn, Colour::warn)
                                                  : std::pair(Icon::err, Colour::err);
    c.icon(icon, with, x + 35, middle);
    const auto lines = message_lines(look);
    for (size_t i = 0; i < lines.size(); ++i)
        c.words(lines[i], Role::text, text_value, x + 62,
                lines.size() > 1 ? middle - 13 + 26 * float(i) : middle);
}

void draw_veil(Canvas& c) {
    if (theme().one_bit)
        c.pale(c.box);
    else
        c.fill(c.box, veil, 0, theme().veil_opacity);
}

void draw_curtain(Canvas& c, const std::string& words) {
    c.fill(c.box, bg);
    c.words(words, Role::text, text_value, 400, 240, {Side::middle});
}

void draw_card(Canvas& c, const CardLook& look) {
    draw_veil(c);
    std::vector<std::string> lines;
    for (const auto& paragraph : look.lines)
        for (auto& line : lines_of(paragraph, Role::list, 508, 4)) lines.push_back(std::move(line));
    if (lines.size() > 4) lines.resize(4);

    // Each thing has its middle so far under the one before, and the card ends 27 under the last.
    float last = 28;
    const float code = look.code.empty() ? 0 : last += 54;
    std::vector<float> places;
    for (size_t i = 0; i < lines.size(); ++i)
        places.push_back(last += i ? 24 : look.code.empty() ? 34.5f : 44);
    const float facts = last + (lines.empty() ? 37 : 33);
    if (!look.facts.empty()) last = facts + 30 * float(look.facts.size() - 1);
    int bar = 0;
    float under = 0;
    if (look.progress >= 0) {
        bar = int(last + 27.5f);
        last = float(bar) + 5;
        if (!look.doing.empty() || !look.how_far.empty()) last = under = float(bar) + 31;
    }
    const int h = int(last + 27.5f);
    const Box card{120, 272 - h / 2, 560, h};
    const int corner = theme().card_corner;
    const float top = float(card.y);
    c.fill(card, dialog, corner);
    c.frame(card, control_border, 1, corner);
    c.words(look.title, Role::text, text_value, 146, top + 28, {Side::left, 508});
    if (code > 0) {
        const size_t half = look.code.size() / 2;
        const int cell = theme().pad.digit + 6, gap = 28;
        int x = 400 - (cell * int(look.code.size()) + gap) / 2;
        for (size_t i = 0; i < look.code.size(); ++i) {
            if (i == half) x += gap;
            c.words(std::string_view(&look.code[i], 1), Role::pad, text_value, float(x) + float(cell) / 2,
                    top + code, {Side::middle});
            x += cell;
        }
    }
    for (size_t i = 0; i < lines.size(); ++i) c.words(lines[i], Role::list, text, 146, top + places[i]);
    for (size_t i = 0; i < look.facts.size(); ++i) {
        const CardLook::Fact& fact = look.facts[i];
        const float middle = top + facts + 30 * float(i);
        const int taken = c.words(fact.name, Role::list, text_dim, 146, middle, {Side::left, 254});
        c.words(fact.value, Role::list, fact.warn ? warn : text_value, 654, middle,
                {Side::right, 508 - taken - 16});
        if (i + 1 < look.facts.size()) c.fill({146, int(middle) + 14, 508, 1}, dialog_border);
    }
    if (look.progress < 0) return;
    const Box track_box{146, card.y + bar, 508, 10};
    c.fill(track_box, track, 5);
    c.frame(track_box, track_line, 1, 5);
    c.fill({146, card.y + bar, 508 * std::min(look.progress, 1000) / 1000, 10}, fill, 5);
    c.words(look.doing, Role::small, text_dim, 146, top + under, {Side::left, 420});
    c.words(look.how_far, Role::small, text_dim, 654, top + under, {Side::right});
}
}  // namespace ox
