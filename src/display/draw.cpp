#include "draw.hpp"

#include <algorithm>
#include <cmath>

#include "letters.hpp"

namespace ox {
static lv_area_t area_of(Box b) {
    return {b.x, b.y, b.x + b.w - 1, b.y + b.h - 1};
}

int width_of(std::string_view text, Role role, int spacing) {
    if (text.empty()) return 0;
    // LVGL leaves out spaces at the end, but here something may follow them.
    const size_t words = text.find_last_not_of(' ') + 1, spaces = text.size() - words;
    const int space = lv_font_get_glyph_width(font(role), ' ', 0) + spacing;
    lv_point_t size{};
    if (words)
        lv_text_get_size(&size, std::string(text.substr(0, words)).c_str(), font(role), spacing, 0,
                         LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x + int(spaces) * space;
}

int spacing_to_fit(std::string_view text, Role role, int most) {
    const int closest = theme().one_bit ? -1 : -2;  // letters of whole dots run into each other at 2
    for (int spacing = 0; spacing >= closest; --spacing)
        if (width_of(text, role, spacing) <= most) return spacing;
    return 0;
}

// Letters stand in cells with empty dots on both sides, and not the same number of them. So words are centred
// by what's drawn of the first and of the last one: this is how far their cells then lie to the right. A
// digit counts as a 0, or a running time would shake.
static float beside_the_middle(const std::string& text, Role role) {
    size_t last = text.size() - 1;
    while (last > 0 && !begins_letter(text[last])) --last;
    const auto cell = [role](std::string from) {
        char32_t letter = take_letter(from);
        if (letter >= '0' && letter <= '9') letter = '0';
        lv_font_glyph_dsc_t out{};
        lv_font_get_glyph_dsc(font(role), &out, letter, 0);
        return out;
    };
    const auto first = cell(text), end = cell(text.substr(last));
    return float(int(end.adv_w) - end.ofs_x - end.box_w - first.ofs_x) / 2;
}

std::string cut(std::string_view text, Role role, int most, int spacing) {
    text = text.substr(0, place_of_letter(text, std::max(most, 0) + 1));  // no letter is narrower than a dot
    if (width_of(text, role, spacing) <= most) return std::string(text);
    const auto first = [text](int letters) {
        const std::string_view part = text.substr(0, place_of_letter(text, letters));
        return std::string(part.substr(0, part.find_last_not_of(' ') + 1)) + "…";
    };
    int fits = 0, too_many = letters_in(text);
    while (too_many - fits > 1) {
        const int letters = (fits + too_many) / 2;
        (width_of(first(letters), role, spacing) <= most ? fits : too_many) = letters;
    }
    return first(fits);
}

std::vector<std::string> lines_of(std::string_view text, Role role, int width, size_t most_lines) {
    std::vector<std::string> out;
    std::string line;
    while (!text.empty()) {
        const size_t end = text.find(' ');
        const std::string word(text.substr(0, end));
        const std::string longer = line.empty() ? word : line + " " + word;
        if (!line.empty() && width_of(longer, role) > width) {
            if (out.size() + 1 ==
                most_lines) {  // no room for another line: the rest goes on this one, and is cut
                line += " " + std::string(text);
                break;
            }
            out.push_back(line);
            line = word;
        } else {
            line = longer;
        }
        text = end == text.npos ? std::string_view() : text.substr(end + 1);
    }
    out.push_back(cut(line, role, width));
    return out;
}

bool Canvas::seen(Box b) const {
    const lv_area_t& now = layer_->_clip_area;
    return b.x <= now.x2 && b.x + b.w > now.x1 && b.y <= now.y2 && b.y + b.h > now.y1;
}

void Canvas::fill(Box b, Rgb with, int corner, int percent) {
    if (with == none || b.w <= 0 || b.h <= 0 || !seen(b)) return;
    lv_draw_fill_dsc_t look;
    lv_draw_fill_dsc_init(&look);
    look.color = lv_color_hex(with);
    look.opa = lv_opa_t(percent * 255 / 100);
    look.radius = corner;
    const lv_area_t area = area_of(b);
    lv_draw_fill(layer_, &look, &area);
}

void Canvas::fill(Box b, Colour with, int corner, int percent) {
    fill(b, colour(with), corner, percent);
}

void Canvas::frame(Box b, Colour with, int width, int corner) {
    if (colour(with) == none || width <= 0 || b.w <= 0 || b.h <= 0 || !seen(b)) return;
    lv_draw_border_dsc_t look;
    lv_draw_border_dsc_init(&look);
    look.color = lv_color_hex(colour(with));
    look.width = width;
    look.radius = corner;
    const lv_area_t area = area_of(b);
    lv_draw_border(layer_, &look, &area);
}

void Canvas::plate(Box b, Plate which) {
    if (!seen(b)) return;
    lv_draw_image_dsc_t look;
    lv_draw_image_dsc_init(&look);
    look.src = plate_picture(which, b.w, b.h);
    const lv_area_t area = area_of(b);
    lv_draw_image(layer_, &look, &area);
}

int Canvas::words(std::string_view text, Role role, Colour with, float x, float middle, Lettering how) {
    if (text.empty()) return 0;
    std::string shown(text);
    std::replace_if(
        shown.begin(), shown.end(), [](char c) { return uint8_t(c) < ' '; }, ' ');  // it's one line
    if (how.most) shown = cut(shown, role, how.most, how.spacing);
    const auto* f = font(role);
    const int width = width_of(shown, role, how.spacing);
    const float left = how.side == Side::left    ? x
                       : how.side == Side::right ? x - float(width)
                                                 : x - float(width) / 2 + beside_the_middle(shown, role);
    const int top_of_capitals = int(std::floor(middle - float(capitals_of(role)) / 2));
    const Box where{int(left), top_of_capitals + capitals_of(role) - (f->line_height - f->base_line), width,
                    f->line_height};
    if (!seen(where)) return width;
    lv_draw_label_dsc_t look;
    lv_draw_label_dsc_init(&look);
    look.font = f;
    look.color = lv_color_hex(colour(with));
    look.letter_space = how.spacing;
    look.text = shown.c_str();
    look.text_local = 1;
    const lv_area_t area = area_of(where);
    lv_draw_label(layer_, &look, &area);
    return width;
}

std::vector<int> Canvas::digits(const std::string& number, Role role, Theme::Cell cell, Colour with,
                                int right, float middle) {
    std::vector<int> begins(number.size());
    for (size_t i = number.size(); i-- > 0;) {
        const int width = number[i] == '.' ? cell.dot : cell.digit;
        right -= width;
        begins[i] = right;
        const std::string_view one(&number[i], 1);
        if (seen({right, box.y, width, box.h}))
            words(one, role, with, float(right) + float(width - width_of(one, role)) / 2, middle);
    }
    return begins;
}

// From its first column with anything in it to its last.
static std::pair<int, int> drawn_of(const lv_image_dsc_t& icon) {
    const int side = int(icon.header.w);
    int first = side, last = 0;
    for (int i = 0; i < side * side; ++i)
        if (icon.data[i] >= 128) first = std::min(first, i % side), last = std::max(last, i % side);
    return {first, last};
}

int width_of(Icon icon) {
    if (icon == Icon::none) return 0;
    const auto [first, last] = drawn_of(picture(icon, theme().one_bit));
    return last - first + 1;
}

void Canvas::icon(Icon which, Colour with, float x, float y, Side side) {
    if (which == Icon::none) return;
    const auto& drawing = ox::picture(which, theme().one_bit);
    if (side != Side::middle) {
        const auto [first, last] = drawn_of(drawing);
        x += float(drawing.header.w) / 2 - float(side == Side::left ? first : last + 1);
    }
    const Box where{int(std::floor(x - float(drawing.header.w) / 2)),
                    int(std::floor(y - float(drawing.header.h) / 2)), int(drawing.header.w),
                    int(drawing.header.h)};
    if (!seen(where)) return;
    lv_draw_image_dsc_t look;
    lv_draw_image_dsc_init(&look);
    look.src = &drawing;
    look.recolor = lv_color_hex(colour(with));
    look.recolor_opa = LV_OPA_COVER;
    const lv_area_t area = area_of(where);
    lv_draw_image(layer_, &look, &area);
}

void Canvas::symbol(uint32_t letter, Role role, Colour with, float x, float y) {
    const auto* f = font(role);
    lv_font_glyph_dsc_t glyph{};
    if (!lv_font_get_glyph_dsc(f, &glyph, letter, 0)) return;
    const int left = int(std::floor(x - float(glyph.box_w) / 2)),
              top = int(std::floor(y - float(glyph.box_h) / 2));
    if (!seen({left, top, glyph.box_w, glyph.box_h})) return;
    lv_draw_label_dsc_t look;
    lv_draw_label_dsc_init(&look);
    look.font = f;
    look.color = lv_color_hex(colour(with));
    const lv_point_t at{left - glyph.ofs_x,
                        top - (f->line_height - f->base_line - glyph.ofs_y - glyph.box_h)};
    lv_draw_character(layer_, &look, &at, letter);
}

void Canvas::picture(const lv_image_dsc_t& picture, int x, int y) {
    const Box where{x, y, int(picture.header.w), int(picture.header.h)};
    if (!seen(where)) return;
    lv_draw_image_dsc_t look;
    lv_draw_image_dsc_init(&look);
    look.src = &picture;
    const lv_area_t area = area_of(where);
    lv_draw_image(layer_, &look, &area);
}

void Canvas::line(float x0, float y0, float x1, float y1, Colour with, int width) {
    const auto reach = float(width);
    const Box where{int(std::min(x0, x1) - reach), int(std::min(y0, y1) - reach),
                    int(std::abs(x1 - x0) + 2 * reach + 1), int(std::abs(y1 - y0) + 2 * reach + 1)};
    if (!seen(where)) return;
    lv_draw_line_dsc_t look;
    lv_draw_line_dsc_init(&look);
    look.p1 = {lv_value_precise_t(x0), lv_value_precise_t(y0)};
    look.p2 = {lv_value_precise_t(x1), lv_value_precise_t(y1)};
    look.width = width;
    look.color = lv_color_hex(colour(with));
    lv_draw_line(layer_, &look);
}

void Canvas::arc(int x, int y, int radius, int width, float from, float to, Colour with) {
    if (!seen({x - radius, y - radius, 2 * radius + 1, 2 * radius + 1})) return;
    lv_draw_arc_dsc_t look;
    lv_draw_arc_dsc_init(&look);
    look.center = {x, y};
    look.radius = uint16_t(radius);
    look.width = width;
    look.start_angle = lv_value_precise_t(from);
    look.end_angle = lv_value_precise_t(to);
    look.color = lv_color_hex(colour(with));
    lv_draw_arc(layer_, &look);
}

void Canvas::ring(float x, float y, float radius, float width, Colour with) {
    const int left = int(std::lround(x - radius)), top = int(std::lround(y - radius)),
              size = int(std::lround(2 * radius));
    frame({left, top, size, size}, with, int(std::lround(width)), LV_RADIUS_CIRCLE);
}

void Canvas::dot(float x, float y, float radius, Colour with) {
    const int left = int(std::lround(x - radius)), top = int(std::lround(y - radius)),
              size = int(std::lround(2 * radius));
    fill({left, top, size, size}, with, LV_RADIUS_CIRCLE);
}

void Canvas::triangle(const lv_point_t (&corners)[3], Colour with) {
    lv_draw_triangle_dsc_t look;
    lv_draw_triangle_dsc_init(&look);
    for (int i = 0; i < 3; ++i) look.p[i] = lv_point_to_precise(&corners[i]);
    look.color = lv_color_hex(colour(with));
    lv_draw_triangle(layer_, &look);
}

// A pattern of 32 x 32 dots that LVGL repeats. It stays in step with the screen, so two boxes next to each
// other fit.
static const lv_image_dsc_t& pattern(bool every_second) {
    static const auto make = [](bool half) {
        std::vector<uint8_t> dots(32 * 32);
        for (size_t y = 0; y < 32; ++y)
            for (size_t x = 0; x < 32; ++x)
                dots[y * 32 + x] =
                    (half ? (x + y) % 2 == 1 : (x % 4 == 0 && y % 4 == 0) || (x % 4 == 2 && y % 4 == 2)) ? 255
                                                                                                         : 0;
        return dots;
    };
    static const std::vector<uint8_t> masks[2] = {make(false), make(true)};
    static const auto image = [](const std::vector<uint8_t>& mask) {
        lv_image_dsc_t out{};
        out.header.magic = LV_IMAGE_HEADER_MAGIC;
        out.header.cf = LV_COLOR_FORMAT_A8;
        out.header.w = out.header.h = out.header.stride = 32;
        out.data_size = uint32_t(mask.size());
        out.data = mask.data();
        return out;
    };
    static const lv_image_dsc_t images[2] = {image(masks[0]), image(masks[1])};
    return images[every_second];
}

static void draw_pattern(lv_layer_t* layer, Box b, bool every_second, Rgb with) {
    lv_draw_image_dsc_t look;
    lv_draw_image_dsc_init(&look);
    look.src = &pattern(every_second);
    look.recolor = lv_color_hex(with);
    look.recolor_opa = LV_OPA_COVER;
    look.tile = 1;
    look.image_area = {0, 0, LV_HOR_RES - 1, LV_VER_RES - 1};
    // LVGL fills whole patterns of an A8 picture, also where they reach outside the box.
    const lv_area_t area = area_of(b), all = layer->_clip_area;
    layer->_clip_area = {std::max(all.x1, area.x1), std::max(all.y1, area.y1), std::min(all.x2, area.x2),
                         std::min(all.y2, area.y2)};
    lv_draw_image(layer, &look, &area);
    layer->_clip_area = all;
}

void Canvas::pale(Box b) {
    if (theme().one_bit && seen(b)) draw_pattern(layer_, b, true, paper);
}

void Canvas::dots(Box b, Colour with) {
    if (colour(with) != none && seen(b)) draw_pattern(layer_, b, false, colour(with));
}
}  // namespace ox
