#include "flags.hpp"

#include <png.h>

#include <algorithm>
#include <array>
#include <vector>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox {
constexpr int width = 16, height = 12;
// The flags in data/flags.png from top to bottom. They are flagcdn.com's (public domain), as OpenX6X00 made
// them small in src/flags.h.
constexpr std::string_view countries =
    "adaeafagaialamaoaqarasatauawaxazbabbbdbebfbgbhbibjbmbnbobqbrbsbtbvbwbybzcacccdcfcgchcickclcmcncocrcu"
    "cvcwcxcyczdedjdkdmdodzeceeegeheresetfifjfkfmfofrgagbgdgegfggghgiglgmgngpgqgrgtgugwgyhkhmhnhrhthuidie"
    "iliminioiqirisitjejmjojpkekgkhkikmknkpkrkwkykzlalblclilklrlsltlulvlymamcmdmemgmhmkmlmmmnmompmqmrmsmt"
    "mumvmwmxmymznancnengninlnonpnrnunzompapepfpgphpkplpmpnprpsptpwpyqarorsrurwsasbscsdsesgshsisjskslsmsn"
    "sosrssstsvsxsysztctdtgthtjtktltmtntotrtttvtwtzuaugumunusuyuzvavcvevgvivnvuwfwsxixkyeytzazmzw";

struct Flag {
    std::array<uint8_t, width * height * 4> smooth;  // blue first, as LVGL has it
    std::array<uint8_t, width / 8 * height> dots{};  // 1-bit
};

static std::vector<Flag> read_flags() {
    const std::string file = paths::share("flags.png");
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    std::vector<uint8_t> pixels;
    if (png_image_begin_read_from_file(&image, file.c_str())) {
        image.format = PNG_FORMAT_BGRA;
        pixels.resize(PNG_IMAGE_SIZE(image));
        png_image_finish_read(&image, nullptr, pixels.data(), 0, nullptr);
    }
    if (image.width != width || image.height != countries.size() / 2 * height || PNG_IMAGE_FAILED(image)) {
        png_image_free(&image);
        log_warning("No flags: can't read " + file);
        return {};
    }
    // Ordered dots: a flag of two colours then still looks like two.
    constexpr uint8_t order[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    std::vector<Flag> flags(countries.size() / 2);
    for (size_t i = 0; i < flags.size(); ++i) {
        std::copy_n(pixels.data() + i * flags[i].smooth.size(), flags[i].smooth.size(),
                    flags[i].smooth.data());
        for (size_t at = 0; at < width * height; ++at) {
            const auto* dot = &flags[i].smooth[at * 4];
            const int light = (dot[0] * 11 + dot[1] * 59 + dot[2] * 30) / 100;
            const size_t x = at % width, y = at / width;
            if ((255 - light) * 16 > (order[y % 4][x % 4] * 2 + 1) * 255 / 2)
                flags[i].dots[at / 8] |= uint8_t(128 >> (x % 8));
        }
    }
    return flags;
}

void draw_flag(Canvas& canvas, int x, int y, std::string_view country) {
    static const std::vector<Flag> flags = read_flags();
    size_t at = countries.find(country);
    while (at != countries.npos && at % 2) at = countries.find(country, at + 1);
    if (country.size() != 2 || at == countries.npos || at / 2 >= flags.size()) return;
    const Flag& flag = flags[at / 2];
    lv_image_dsc_t picture{};
    picture.header.magic = LV_IMAGE_HEADER_MAGIC;
    picture.header.w = width;
    picture.header.h = height;
    const Box around{x - 1, y - 1, width + 2, height + 2};  // else a dark band can't be told from the row
    if (theme().one_bit) {
        canvas.fill({x - 2, y - 2, width + 4, height + 4}, paper);  // so that the frame shows on a chosen row
        canvas.frame(around, Colour::text);
        for (int i = 0; i < width * height; ++i)
            if (flag.dots[size_t(i / 8)] & (128 >> (i % 8)))
                canvas.fill({x + i % width, y + i / width, 1, 1}, ink);
        return;
    }
    picture.header.cf = LV_COLOR_FORMAT_XRGB8888;
    picture.header.stride = width * 4;
    picture.data_size = uint32_t(flag.smooth.size());
    picture.data = flag.smooth.data();
    canvas.frame(around, Colour::dialog_border);
    canvas.picture(picture, x, y);
}
}  // namespace ox
