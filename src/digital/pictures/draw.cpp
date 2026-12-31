#include "draw.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "letters/letters.hpp"

namespace ox::digital {
namespace {
constexpr int edge = 2, margin = 8;

// The words in white on black, one dot of the letters for each.
Raster written(const std::string& words) {
    Raster out(static_cast<int>(words.size()) * letter_w, letter_h, 1);
    for (size_t i = 0; i < words.size(); ++i) {
        const char* where = words[i] ? std::strchr(letters_there, words[i]) : nullptr;
        if (!where) continue;
        const uint16_t* rows = letters[where - letters_there];
        for (int y = 0; y < letter_h; ++y)
            for (int x = 0; x < letter_w; ++x)
                if (rows[y] >> (letter_w - 1 - x) & 1) *out.at(static_cast<int>(i) * letter_w + x, y) = 255;
    }
    return out;
}

// How much ink is on a dot or beside it.
int thick(const Raster& ink, int x, int y) {
    int most = 0;
    for (int b = std::max(0, y - edge); b <= std::min(ink.h - 1, y + edge); ++b)
        for (int a = std::max(0, x - edge); a <= std::min(ink.w - 1, x + edge); ++a)
            most = std::max<int>(most, *ink.at(a, b));
    return most;
}
}  // namespace

void draw_words(Raster& picture, const std::string& words, Corner corner) {
    if (words.empty() || picture.w < 4 * margin || picture.h < 4 * margin) return;
    const Raster ink = at_most(written(words), picture.w - 2 * margin);
    const bool top = corner == Corner::top_left;
    const int left = top ? margin : picture.w - margin - ink.w;
    const int up = top ? margin : picture.h - margin - ink.h;
    for (int y = -edge; y < ink.h + edge; ++y)
        for (int x = -edge; x < ink.w + edge; ++x) {
            const int to_x = left + x, to_y = up + y;
            if (to_x < 0 || to_y < 0 || to_x >= picture.w || to_y >= picture.h) continue;
            const int dark = thick(ink, x, y);
            const bool inside = x >= 0 && y >= 0 && x < ink.w && y < ink.h;
            const int white = inside ? *ink.at(x, y) : 0;
            uint8_t* dot = picture.at(to_x, to_y);
            for (int k = 0; k < picture.colours; ++k) {
                const int under = dot[k] * (255 - dark) / 255;
                dot[k] = static_cast<uint8_t>(under + (255 - under) * white / 255);
            }
        }
}

Raster test_card(int w, int h) {
    constexpr std::array<std::array<uint8_t, 3>, 8> bars{{{230, 230, 230},
                                                          {220, 210, 40},
                                                          {40, 200, 210},
                                                          {50, 180, 60},
                                                          {200, 60, 190},
                                                          {210, 50, 40},
                                                          {50, 70, 200},
                                                          {25, 25, 25}}};
    Raster out(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* dot = out.at(x, y);
            const auto grey = [&](int v) { std::fill_n(dot, 3, static_cast<uint8_t>(v)); };
            if (y < h * 5 / 8)
                std::copy_n(bars[static_cast<size_t>(x * 8 / w)].begin(), 3, dot);
            else if (y < h * 6 / 8)
                grey(255 * x / (w - 1));
            else
                grey(x / (1 + x * 8 / w) % 2 ? 200 : 60);  // lines of 1 to 8 dots
        }
    return out;
}
}  // namespace ox::digital
