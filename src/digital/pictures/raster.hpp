#pragma once
// A picture in memory, and as the bytes of a file. PNG for everything we keep; the web page also sends JPEG.
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ox::digital {
struct Raster {
    int w = 0, h = 0;
    int colours = 3;  // red, green and blue, or 1: grey
    std::vector<uint8_t> dots;

    Raster() = default;
    Raster(int width, int height, int each = 3);
    uint8_t* at(int x, int y);
    const uint8_t* at(int x, int y) const;
};

// Texts that go into a PNG, by their keyword.
using Texts = std::map<std::string, std::string>;

enum class Squeeze { quickly, well };
std::string png_of(const Raster& picture, const Texts& texts = {}, Squeeze how = Squeeze::well);

// The texts that stand before the picture itself. The beginning of the file is enough. Nothing: not a PNG.
std::optional<Texts> texts_in(std::string_view png);
// The same PNG with these texts in place of those it had. Throws when it isn't one.
std::string with_texts(std::string_view png, const Texts& texts);

// In red, green and blue, whatever it was. Nothing when it's neither PNG nor JPEG, is damaged, or has more
// than 20 million dots. A big JPEG comes smaller, but with at least `enough` dots on its longer side.
std::optional<Raster> picture_in(std::string_view file, int enough = 1 << 20);

// Cut to this shape in the middle, and made this size.
Raster filling(const Raster& picture, int w, int h);
// All of it, so that its longer side has at most this many dots.
Raster at_most(const Raster& picture, int longer);
}  // namespace ox::digital
