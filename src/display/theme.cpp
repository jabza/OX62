#include "theme.hpp"

#include "plates.hpp"

namespace ox {
static const Theme* current = &themes[0];
static OwnColours own;
static int changes = 0;
static std::array<int, size_t(Role::count)> middles, capitals;

const Theme& theme() {
    return *current;
}
const Theme& theme_named(const std::string& name) {
    for (const auto& t : themes)
        if (t.name == name) return t;
    return themes[0];
}
// The same, darker: what the theme has as a second shade of a colour.
static Rgb darker(Rgb of, int percent) {
    Rgb out = 0;
    for (const int shift : {0, 8, 16}) out |= (of >> shift & 0xFF) * Rgb(percent) / 100 << shift;
    return out;
}

static Rgb own_colour(Colour which) {
    const auto shade_of = [](Rgb of, int percent) { return of == none ? none : darker(of, percent); };
    switch (which) {
        case Colour::trace:
            return own.line;
        case Colour::peak_line:
            return shade_of(own.line, 45);
        case Colour::trace_top:
            return own.fill;
        case Colour::trace_bottom:
            return shade_of(own.fill, 25);
        case Colour::shade:
            return own.shade;
        case Colour::text:
            return own.text;
        default:
            return none;
    }
}

Rgb colour(Colour which) {
    if (!current->one_bit)
        if (const Rgb mine = own_colour(which); mine != none) return mine;
    return colours[size_t(which)][size_t(current - themes.data())];
}

std::span<const Theme::Stop> waterfall_colours() {
    // From OpenX6X00, src/waterfall_view.c.
    using Stop = Theme::Stop;
    static constexpr Stop blue[] = {{0, 0x000000},   {.2f, 0x001040}, {.4f, 0x0040A0},
                                    {.6f, 0x0090FF}, {.8f, 0x40E0FF}, {1, 0xFFFFFF}};
    static constexpr Stop fire[] = {{0, 0x000000},    {.17f, 0x400000}, {.33f, 0xA00000}, {.5f, 0xFF4000},
                                    {.67f, 0xFFA000}, {.83f, 0xFFFF60}, {1, 0xFFFFFF}};
    static constexpr Stop rainbow[] = {{0, 0x000000},    {.14f, 0x0000A0}, {.29f, 0x0080FF}, {.43f, 0x00E0A0},
                                       {.57f, 0x80FF00}, {.71f, 0xFFE000}, {.86f, 0xFF4000}, {1, 0xFF0000}};
    static constexpr Stop grey[] = {{0, 0x000000}, {1, 0xFFFFFF}};
    if (current->one_bit || own.waterfall == "theme") return current->waterfall;
    if (own.waterfall == "blue") return blue;
    if (own.waterfall == "fire") return fire;
    if (own.waterfall == "rainbow") return rainbow;
    if (own.waterfall == "grey") return grey;
    return themes[0].waterfall;  // green
}

std::span<const Theme::Stop> spectrum_colours() {
    return own.fill == none ? current->spectrum : std::span<const Theme::Stop>();
}

void set_own_colours(const OwnColours& next) {
    if (next == own) return;
    own = next;
    ++changes;
    if (lv_display_get_default()) lv_obj_invalidate(lv_screen_active());
}
int colours_changed() {
    return changes;
}

// The fonts have the letters of western Europe. Names of networks and people have others too, and would show
// boxes: "Łódź", or the ’ in the name of every iPhone. The nearest letter stands in for those.
static uint32_t stand_in(uint32_t letter) {
    static constexpr char from_0x100[] =
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNn"
        "OoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    static_assert(sizeof from_0x100 == 0x80 + 1);
    if (letter >= 0x100 && letter < 0x180) return uint8_t(from_0x100[letter - 0x100]);
    if (letter >= 0x218 && letter < 0x21C) return uint8_t("SsTt"[letter - 0x218]);  // Romanian
    if (letter >= 0x2000 && letter <= 0x200A) return ' ';
    if (letter >= 0x2010 && letter <= 0x2015) return '-';
    if (letter >= 0x2018 && letter <= 0x201B) return '\'';
    if (letter >= 0x201C && letter <= 0x201F) return '"';
    return letter;
}

static bool look_up(const lv_font_t* font, lv_font_glyph_dsc_t* glyph, uint32_t letter, uint32_t next) {
    return lv_font_get_glyph_dsc_fmt_txt(font, glyph, stand_in(letter), stand_in(next));
}

static std::array<lv_font_t, size_t(Role::count)> fonts;  // the theme's, with look_up

const lv_font_t* font(Role role) {
    return &fonts[size_t(role)];
}
int middle_of(Role role) {
    return middles[size_t(role)];
}
int capitals_of(Role role) {
    return capitals[size_t(role)];
}

static int height_of_capitals(const lv_font_t* font) {
    lv_font_glyph_dsc_t glyph{};
    for (const uint32_t letter : {'H', '0'})
        if (lv_font_get_glyph_dsc(font, &glyph, letter, 0) && glyph.box_h) return glyph.box_h;
    return font->line_height;
}

void set_theme(const Theme& next) {
    current = &next;
    ++changes;
    forget_plates();
    for (size_t i = 0; i < middles.size(); ++i) {
        const auto* f = &(fonts[i] = *next.fonts[i]);
        fonts[i].get_glyph_dsc = look_up;
        capitals[i] = height_of_capitals(f);
        // Fonts leave different room above their capitals, and accents add to it. Counting from the middle of
        // the capitals puts a line in the same place in every theme.
        middles[i] = Role(i) == Role::symbol || Role(i) == Role::bolt
                         ? f->line_height / 2
                         : f->line_height - f->base_line - capitals[i] + (capitals[i] + 1) / 2;
    }
    if (lv_display_get_default()) lv_obj_invalidate(lv_screen_active());
}
}  // namespace ox
