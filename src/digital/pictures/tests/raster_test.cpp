// Files that are pictures, files that nearly are, and what happens to a picture on its way out.
#include "digital/pictures/raster.hpp"

#include <jpeglib.h>

#include <algorithm>
#include <cstdlib>
#include <random>

#include "check.hpp"
#include "digital/pictures/clean.hpp"
#include "digital/pictures/draw.hpp"

using namespace ox::digital;

namespace {
Raster shades(int w, int h, int colours = 3) {
    Raster out(w, h, colours);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int k = 0; k < colours; ++k)
                out.at(x, y)[k] = static_cast<uint8_t>((x * 255 / w + y * 128 / h + 40 * k) % 256);
    return out;
}

std::string jpeg_of(const Raster& r, bool in_passes = false) {
    jpeg_compress_struct jpeg{};
    jpeg_error_mgr errors{};
    jpeg.err = jpeg_std_error(&errors);
    jpeg_create_compress(&jpeg);
    unsigned char* bytes = nullptr;
    unsigned long n = 0;
    jpeg_mem_dest(&jpeg, &bytes, &n);
    jpeg.image_width = static_cast<JDIMENSION>(r.w);
    jpeg.image_height = static_cast<JDIMENSION>(r.h);
    jpeg.input_components = r.colours;
    jpeg.in_color_space = r.colours == 3 ? JCS_RGB : JCS_GRAYSCALE;
    jpeg_set_defaults(&jpeg);
    if (in_passes) jpeg_simple_progression(&jpeg);
    jpeg_start_compress(&jpeg, TRUE);
    while (jpeg.next_scanline < jpeg.image_height) {
        auto* row = const_cast<uint8_t*>(r.at(0, static_cast<int>(jpeg.next_scanline)));
        jpeg_write_scanlines(&jpeg, &row, 1);
    }
    jpeg_finish_compress(&jpeg);
    std::string out(reinterpret_cast<char*>(bytes), n);
    jpeg_destroy_compress(&jpeg);
    std::free(bytes);
    return out;
}

void files() {
    const Raster r = shades(70, 41);
    for (const Squeeze how : {Squeeze::quickly, Squeeze::well}) {
        const std::string png = png_of(r, {{"Title", "Lake"}, {"OX62", R"({"kind":"PD50"})"}}, how);
        const auto back = picture_in(png);
        if (CHECK(back.has_value())) CHECK(back->w == 70 && back->h == 41 && back->dots == r.dots);
        const auto texts = texts_in(png.substr(0, 4096));
        CHECK(texts && *texts == (Texts{{"Title", "Lake"}, {"OX62", R"({"kind":"PD50"})"}}));
        const std::string other = with_texts(png, {{"Title", "Sea"}, {"Description", ""}});
        CHECK(texts_in(other) == Texts({{"Title", "Sea"}}));
        const auto same = picture_in(other);
        CHECK(same && same->dots == r.dots);
    }
    const auto grey = picture_in(png_of(shades(30, 20, 1)));
    CHECK(grey && grey->colours == 3 && grey->at(9, 9)[0] == grey->at(9, 9)[2]);

    const auto jpeg = picture_in(jpeg_of(r));
    if (CHECK(jpeg.has_value())) {
        CHECK(jpeg->w == 70 && jpeg->h == 41);
        CHECK(std::abs(jpeg->at(30, 20)[0] - r.at(30, 20)[0]) < 12);
    }
    const auto from_grey = picture_in(jpeg_of(shades(30, 20, 1)));
    CHECK(from_grey && from_grey->colours == 3);
    // A camera's picture comes smaller, but never smaller than asked for.
    const auto less = picture_in(jpeg_of(shades(3000, 2000)), 640);
    CHECK(less && less->w == 750 && less->h == 500);
}

// A small file can have the same pass over a big picture a hundred thousand times, and keep the radio busy
// for hours.
void endless_passes() {
    const std::string good = jpeg_of(shades(60, 60), true);
    CHECK(picture_in(good).has_value());
    const size_t last = good.rfind("\xff\xda"), end = good.rfind("\xff\xd9");
    std::string bad = good.substr(0, end);
    for (int i = 0; i < 1000; ++i) bad += good.substr(last, end - last);
    CHECK(!picture_in(bad + good.substr(end)).has_value());
}

void not_pictures() {
    CHECK(!picture_in(""));
    CHECK(!picture_in("Hello"));
    CHECK(!texts_in("Hello"));
    bool threw = false;
    try {
        with_texts("Hello", {});
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);

    // Cut anywhere, and with any byte wrong: a picture or nothing, but never harm.
    std::mt19937 random(4);
    for (const std::string& good : {png_of(shades(60, 60)), jpeg_of(shades(60, 60))}) {
        for (size_t n = 0; n < good.size(); n += 1 + good.size() / 150) picture_in(good.substr(0, n));
        for (int i = 0; i < 600; ++i) {
            std::string bad = good;
            for (int k = 0; k <= i % 4; ++k) bad[random() % bad.size()] = static_cast<char>(random());
            picture_in(bad);
            texts_in(bad);
        }
    }
    // One that says it is enormous.
    std::string big = png_of(shades(8, 8));
    big[16] = big[20] = 0;
    big[17] = big[21] = 0;
    big[18] = big[22] = static_cast<char>(0xf0);
    CHECK(!picture_in(big));
}

void sizes() {
    const Raster half = filling(shades(640, 480), 320, 240);
    CHECK(half.w == 320 && half.h == 240);
    CHECK(std::abs(half.at(100, 100)[1] - shades(320, 240).at(100, 100)[1]) < 4);
    // Cut in the middle: the left and the right of a wide one go.
    Raster wide(900, 100);
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 900; ++x) std::fill_n(wide.at(x, y), 3, x >= 400 && x < 500 ? 200 : 10);
    const Raster cut = filling(wide, 50, 50);
    CHECK(cut.at(1, 25)[0] == 200 && cut.at(48, 25)[0] == 200);
    const Raster larger = filling(shades(3, 2), 320, 256);
    CHECK(larger.w == 320 && larger.h == 256);
    CHECK(filling(shades(1, 1), 7, 5).dots.size() == 105);
    CHECK_EQ(at_most(shades(2000, 10), 1280).w, 1280);
    CHECK_EQ(at_most(shades(2000, 1), 1280).h, 1);
    CHECK(at_most(shades(20, 10), 1280).dots == shades(20, 10).dots);
}

int count(const Raster& r, int from_y, int to_y, int least) {
    int n = 0;
    for (int y = from_y; y < to_y; ++y)
        for (int x = 0; x < r.w; ++x) n += r.at(x, y)[0] >= least;
    return n;
}

void words() {
    Raster r(320, 240);
    draw_words(r, "CQ CQ SSTV", Corner::top_left);
    CHECK(count(r, 0, 60, 250) > 800);
    CHECK_EQ(count(r, 60, 240, 1), 0);
    draw_words(r, "N0CALL", Corner::bottom_right);
    CHECK(count(r, 200, 240, 250) > 500);
    // White on white can still be read: it has a dark edge.
    Raster white(320, 240);
    std::fill(white.dots.begin(), white.dots.end(), 255);
    draw_words(white, "N0CALL", Corner::bottom_right);
    CHECK(count(white, 0, 240, 250) < 320 * 240 - 1000);
    // Far too long, or with letters there are none of: smaller, and left out.
    Raster narrow(160, 120);
    draw_words(narrow, "EA8/N0CALL/P DE VP2E/N0CALL/QRP", Corner::top_left);
    CHECK(count(narrow, 0, 40, 100) > 100);
    draw_words(narrow, std::string("\0\xff\n\xc3\xa4", 5), Corner::bottom_right);
    draw_words(narrow, std::string(5000, 'W'), Corner::top_left);
    Raster tiny(3, 3);
    draw_words(tiny, "N0CALL", Corner::top_left);
    const Raster card = test_card(320, 256);
    CHECK(card.at(5, 5)[0] > 200 && card.at(315, 5)[0] < 60);
}

void less_grain() {
    const Raster want = shades(200, 150);
    Raster noisy = want;
    std::mt19937 random(2);
    std::normal_distribution<float> normal(0, 25);
    for (uint8_t& d : noisy.dots) d = static_cast<uint8_t>(std::clamp(d + normal(random), 0.0f, 255.0f));
    const auto off = [&](const Raster& r) {
        double sum = 0;
        for (size_t i = 0; i < r.dots.size(); ++i) sum += std::pow(r.dots[i] - want.dots[i], 2);
        return std::sqrt(sum / static_cast<double>(r.dots.size()));
    };
    const double before = off(noisy);
    Raster stopped = noisy;
    clean(noisy, [] { return false; });
    std::fprintf(stderr, "Grain: %.1f before, %.1f after\n", before, off(noisy));
    CHECK(off(noisy) < before * 0.62);
    const auto untouched = stopped.dots;
    clean(stopped, [] { return true; });
    CHECK(stopped.dots == untouched);
    // Nothing to clean, and nothing there.
    Raster same = want;
    clean(same, [] { return false; });
    CHECK(off(same) < 1.5);
    Raster one(1, 1), empty;
    clean(one, [] { return false; });
    clean(empty, [] { return false; });
}
}  // namespace

int main() {
    files();
    endless_passes();
    not_pictures();
    sizes();
    words();
    less_grain();
    return checks_failed();
}
