// The Matrix rain: still OpenX6X00's own, dot for dot, and what OX62 adds to it.
#include "rain.hpp"

#include <vector>

#include "check.hpp"
#include "moment.hpp"
#include "signals.hpp"
#include "theme.hpp"
#include "window.hpp"

using namespace ox;

namespace {
using Picture = std::vector<uint8_t>;
constexpr Box spectrum{0, 116, 800, 89}, deep{0, 170, 800, 257};

Rgb dot(const Picture& p, int x, int y) {
    const uint8_t* c = &p[size_t((y * 800 + x) * 3)];
    return Rgb(c[0] << 16 | c[1] << 8 | c[2]);
}

uint32_t add(uint32_t sum, const Picture& p, Box box) {
    for (int y = box.y; y < box.y + box.h; ++y)
        for (int x = box.x; x < box.x + box.w; ++x) sum = (sum ^ dot(p, x, y)) * 16777619;
    return sum;
}

Picture drawn(const Window& window, Rain& rain, Box box, bool sending) {
    const auto ground = to_gl(colour(Colour::panel));
    glClearColor(ground[0], ground[1], ground[2], 1);
    glClear(GL_COLOR_BUFFER_BIT);
    rain.draw(window.place(), box, sending);
    return read_picture(window);
}

// The numbers are what OpenX6X00's own code gives with the same clock.
void still_the_original(const Window& window) {
    const auto behind = [&](Box box, auto&& sending) {
        Rain rain;
        uint32_t sum = 0;
        for (int i = 0; i < 1000; ++i, pass(35)) {
            if (i % 20)
                rain.draw(window.place(), box, sending(i));
            else
                sum = add(sum, drawn(window, rain, box, sending(i)), box);
        }
        return sum;
    };
    CHECK_EQ(behind(spectrum, [](int i) { return i / 250 % 2 == 1; }), 3353713993u);
    CHECK_EQ(behind(deep, [](int) { return false; }), 4031052346u);

    // Its pictures begin with the clock. Without the top row, where LVGL 8 sometimes shows the edge of a
    // letter that hasn't begun to fall.
    const auto whole = [&](const char* theme, int slow, uint32_t clock) {
        set_theme(theme_named(theme));
        pass(clock - now_ms());
        FullRain rain;
        rain.start(slow);
        uint32_t sum = 0;
        for (int i = 0; i < 400; pass(10)) {
            if (!rain.move() || i++ % 20) continue;
            rain.draw(window.place());
            sum = add(sum, read_picture(window), {0, FullRain::cell_h, 800, 480 - FullRain::cell_h});
        }
        return sum;
    };
    CHECK_EQ(whole("matrix", 1, 1'000'000), 1779148263u);
    CHECK_EQ(whole("1bit", 3, 2'000'000), 1238701698u);
    set_theme(theme_named("matrix"));
}

// Not drawn for 25 to 50 days, the original stands still until the 50 are over.
void after_a_month(const Window& window) {
    for (const uint32_t days : {1, 25, 30, 49}) {
        Rain rain;
        drawn(window, rain, spectrum, false);
        pass(days * 24 * 3600 * 1000);
        const auto before = drawn(window, rain, spectrum, false);
        pass(500);
        CHECK(drawn(window, rain, spectrum, false) != before);
    }
}

// Display draws in one place, when the last picture is on the screen. So starting doesn't draw.
void the_first_picture() {
    FullRain rain;
    for (int i = 0; i < 2; ++i) {
        rain.start(1);
        CHECK(rain.move());
        CHECK(!rain.move());
    }
}

// In the finished picture: red while sending, and a line of the grid doesn't cut through a letter.
void in_the_spectrum(const Window& window) {
    Signals signals(256);
    Line quiet;
    quiet.centre_hz = 14'100'000, quiet.span_hz = 96'000;
    quiet.db.assign(512, -120);
    Rain alone;
    int grid = 0, crossed = 0, cut = 0;
    for (int i = 0; i < 40; ++i, pass(400)) {
        quiet.sending = i >= 20;
        signals.add(quiet);
        signals.show(0);
        signals.draw_flat(window.place(), spectrum, {}, {quiet.centre_hz, quiet.span_hz}, {});
        const auto all = read_picture(window), rain = drawn(window, alone, spectrum, i >= 20);
        for (int x = 0; x < 800; ++x) {
            const auto letter = [&](int y) { return dot(rain, x, y) != colour(Colour::panel); };
            const int top = spectrum.y, under = spectrum.y + 60;  // above the noise
            bool line = true;
            for (int y = top; y < under; ++y) line = line && (letter(y) || dot(all, x, y) != dot(rain, x, y));
            grid += line;
            for (int y = top; line && y < under; ++y)
                if (letter(y)) ++crossed, cut += dot(all, x, y) != dot(rain, x, y);
        }
    }
    CHECK(grid >= 40 && crossed > 100);
    CHECK_EQ(cut, 0);
}
}  // namespace

int main() {
    lv_init();
    const auto window = open_file();
    stand_still();
    set_theme(theme_named("matrix"));
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    still_the_original(*window);
    after_a_month(*window);
    the_first_picture();
    in_the_spectrum(*window);
    check_gl("the rain");
    return checks_failed();
}
