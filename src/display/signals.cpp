#include "signals.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "theme.hpp"

namespace ox {
constexpr float lines_a_second = 28;
constexpr float noise_level = 26;  // of 255, so that the noise is just seen

static int power_of_two(int most) {
    int out = 1;
    while (out * 2 <= most) out *= 2;
    return out;
}

Signals::Signals(int lines)
    : kept_(lines),
      waterfall_(points_, power_of_two(lines)),
      deep_(deep_columns_, deep_most_, std::max(lines / every_, deep_most_)),
      past_(size_t(lines)),
      deep_levels_(deep_columns_),
      smooth_(points_),
      peak_(points_),
      peak_age_(points_) {
    waterfall_.start(look_.lines_a_row);
}

void Signals::clear() {
    lines_ = shown_ = 0;
    range_ = 0;
    view_ = {};
    empty_waterfalls();
}

void Signals::empty_waterfalls() {
    waterfall_.start(look_.lines_a_row);
    deep_.clear();
    deep_lines_ = 0;
    std::fill(deep_levels_.begin(), deep_levels_.end(), 0);
}

void Signals::set(const SignalsLook& next) {
    if (next == look_) return;
    const SignalsLook was = std::exchange(look_, next);
    colours_ = -1;
    if (was.smoothing != next.smoothing || was.peak_s != next.peak_s) view_ = {};
    if (was.lines_a_row == next.lines_a_row && was.floor == next.floor && was.height == next.height) return;
    empty_waterfalls();
    for (int64_t i = std::max<int64_t>(lines_ - kept_ + 1, 1); i <= lines_; ++i) keep(past(i));
}

void Signals::recolour() {
    // What a dB is worth follows the noise and the strongest signal, slowly.
    const float brighter = range_ > 0 ? look_.brighter_db * (255 - noise_level) / range_ : 0;
    if (colours_ == colours_changed() && std::abs(brighter - brighter_) < 1) return;
    colours_ = colours_changed();
    brighter_ = brighter;
    waterfall_.recolour(noise_level, std::pow(1.1f, float(look_.contrast)), brighter);
    fill_table(table_, {look_.ridges, look_.fill == SignalsLook::Fill::fading});
}

int Signals::lines_in(double seconds) const {
    const int64_t oldest = std::max<int64_t>(lines_ - kept_ + 1, 1);
    double passed = 0;
    int64_t line = lines_;
    for (; line > oldest && passed < seconds; --line) {
        // The clock can be put right at any moment. A step like that isn't time that passed.
        const double step = double(past(line).time_us - past(line - 1).time_us) / 1e6;
        passed += step > 0 && step < 10 ? step : 1 / lines_a_second;
    }
    return int(lines_ - line);
}

double grid_step(double span_hz) {
    const double about = span_hz / 5, ten = std::pow(10, std::floor(std::log10(about)));
    return ten * (about < 1.5 * ten ? 1 : about < 3.5 * ten ? 2 : about < 7.5 * ten ? 5 : 10);
}

// The strongest of the levels in each column, so that a narrow signal is never lost between two of them.
static std::vector<uint8_t> strongest(const std::vector<uint8_t>& levels, int columns) {
    const int points = int(levels.size());
    std::vector<uint8_t> out(static_cast<size_t>(columns));
    for (int c = 0; c < columns; ++c) {
        const int from = c * points / columns, to = std::max(from + 1, (c + 1) * points / columns);
        out[size_t(c)] = *std::max_element(levels.begin() + from, levels.begin() + to);
    }
    return out;
}

void Signals::add(const Line& line) {
    const View from{line.centre_hz, line.span_hz};
    if (line.db.size() < 3 || !from.sane()) return;
    auto all = line.db;
    for (float& db : all) db = db > -250 ? std::min(db, 100.f) : -250;  // also what isn't a number
    // The level and the contrast follow the noise and the strongest signal, slowly enough not to flicker.
    auto sorted = all;
    const auto third = sorted.begin() + int(sorted.size() / 3);
    std::nth_element(sorted.begin(), third, sorted.end());
    const float noise = *third, top = *std::max_element(third, sorted.end());
    const float range = std::clamp(top - noise + 6, 40.f, 90.f);
    const float share = range_ == 0 ? 1 : .05f;
    floor_ += (noise - floor_) * share;
    range_ += (range - range_) * share;
    const float scale = (255 - noise_level) / range_;
    Past& past = past_[size_t(++lines_ % kept_)];
    past.view = from;
    past.shown = on_screen_;
    past.time_us = line.time_us;
    past.sending = line.sending;
    past.levels.clear();
    for (const float db : all)
        past.levels.push_back(uint8_t(std::clamp(noise_level + (db - floor_) * scale, 0.f, 255.f)));
    if (past.levels.size() != points_) past.levels = strongest(past.levels, points_);
    keep(past);
}

// How high a level stands in 3D: the noise up to the floor that's chosen, and a signal from there on.
uint8_t Signals::standing(float level) const {
    const float floor = float(look_.floor) * noise_level / 12, high = float(look_.height) / 40;
    const float over = std::max(level - noise_level, 0.f) * (255 - floor) / (255 - noise_level);
    return uint8_t(std::min(std::min(level, noise_level) * floor / noise_level + over * high, 255.f));
}

void Signals::keep(const Past& line) {
    waterfall_.add(line.levels, line.view, line.shown);
    const auto coarse = strongest(line.levels, deep_columns_);
    for (size_t i = 0; i < deep_columns_; ++i) deep_levels_[i] = std::max(deep_levels_[i], coarse[i]);
    if (++deep_lines_ < every_) return;
    std::vector<uint8_t> calm(deep_levels_.size());
    for (size_t i = 0; i < calm.size(); ++i) {
        const float left = deep_levels_[i ? i - 1 : 0],
                    right = deep_levels_[std::min(i + 1, calm.size() - 1)];
        calm[i] = standing((left + 2 * float(deep_levels_[i]) + right) / 4);
    }
    deep_.add(calm, line.view);
    std::fill(deep_levels_.begin(), deep_levels_.end(), 0);
    deep_lines_ = 0;
}

void Signals::show(int back) {
    if (!lines_) return;
    const int64_t next = lines_ - std::clamp<int64_t>(back, 0, std::min<int64_t>(lines_ - 1, kept_ - 1));
    // After a jump, the lines before it bring the smoothing and the held peaks back: all that a peak can be
    // from, and a second to fall.
    const int before = int((look_.peak_s + 1) * lines_a_second);
    if (next < shown_ || next > shown_ + before || !view_.sane()) {
        shown_ = std::max<int64_t>({next - before, lines_ - kept_, 0});
        view_ = {};
    }
    while (shown_ < next) follow(past(++shown_));
    // Up or down as a whole, in the 2D picture. In 3D the noise has its own floor.
    const float up = range_ > 0 ? look_.level_db * (255 - noise_level) / range_ : 0;
    const auto height = [&](float level) {
        return look_.deep ? standing(level) : uint8_t(std::clamp(level + up, 0.f, 255.f));
    };
    const auto count = size_t(points_);
    std::vector<uint8_t> now(count), held(count);
    for (size_t i = 0; i < points_; ++i) {
        now[i] = height(smooth_[i]);
        held[i] = height(peak_[i]);
    }
    now_.add(now, view_);
    held_.add(held, view_);
}

void Signals::follow(const Past& line) {
    // The held peaks and the smoothing stay with their frequency when the radio is tuned.
    if (line.view.span_hz != view_.span_hz) {
        for (auto* kept : {&smooth_, &peak_}) std::fill(kept->begin(), kept->end(), noise_level);
        std::fill(peak_age_.begin(), peak_age_.end(), 0.f);
        view_ = line.view;
    }
    const double column = view_.span_hz / points_;
    if (const int by = int(std::lround((line.view.centre_hz - view_.centre_hz) / column))) {
        for (auto* kept : {&smooth_, &peak_, &peak_age_}) {
            std::vector<float> moved(size_t(points_), noise_level);
            for (int i = std::max(-by, 0); i < std::min(points_ - by, points_); ++i)
                moved[size_t(i)] = (*kept)[size_t(i + by)];
            *kept = std::move(moved);
        }
        view_.centre_hz += by * column;
    }
    const float share = 2 / float(look_.smoothing + 2), hold = look_.peak_s * lines_a_second;
    for (size_t i = 0; i < points_; ++i) {
        smooth_[i] += (float(line.levels[i]) - smooth_[i]) * share;
        if (++peak_age_[i] > hold) peak_[i] -= 90 / lines_a_second;
        if (smooth_[i] >= peak_[i]) peak_[i] = smooth_[i], peak_age_[i] = 0;
    }
}

void Signals::draw_tuned(Box box, const View& view, const Tuned& tuned) {
    if (empty()) return;
    const float x = float(view.x_of(tuned.hz, box)), left = float(box.x), right = float(box.x + box.w),
                from = std::clamp(float(view.x_of(tuned.hz + tuned.low_hz, box)), left, right),
                to = std::clamp(float(view.x_of(tuned.hz + tuned.high_hz, box)), left, right);
    const float y = float(box.y), h = float(box.h);
    const auto shade = [&](float a, float b) {
        if (b <= a || look_.line.shade <= 0) return;
        if (theme().one_bit)
            quads_.dots(int(std::lround(a)), box.y, int(std::lround(b - a)), box.h, colour(Colour::text));
        else
            quads_.box(a, y, b - a, h, colour(Colour::shade),
                       std::min(1.f, float(theme().shade_opacity) / 100 * look_.line.shade));
    };
    if (look_.line.outside) {
        shade(left, from);
        shade(to, right);
    } else {
        shade(from, to);
    }
    const float half = float(look_.line.width / 2), at = std::round(x);
    if (!look_.line.on || at - half < left || at + half >= right) return;
    if (theme().one_bit) quads_.box(at - half - 1, y, float(look_.line.width) + 2, h, paper);
    // In 1-bit a line of one dot between two of paper is as clear as three of ink.
    const float thin = theme().one_bit ? half : 0;
    quads_.box(at - half + thin, y, float(look_.line.width) - 2 * thin, h, colour(Colour::vfo_line));
}

void Signals::draw_grid(Box box, const View& view, float opacity) {
    if (empty() || !view.sane()) return;
    const double step = grid_step(view.span_hz), left = view.centre_hz - view.span_hz / 2;
    for (double hz = std::ceil(left / step) * step; hz < left + view.span_hz; hz += step) {
        const float x = std::floor(float(view.x_of(hz, box)));
        if (theme().one_bit)
            for (int y = box.y + 1; y < box.y + box.h; y += 4)
                quads_.box(x, float(y), 1, 1, colour(Colour::grid));
        else
            quads_.box(x, float(box.y), 1, float(box.h), colour(Colour::grid), opacity);
    }
}

// Fainter lines across, a quarter of the height apart, to read the strength by.
void Signals::draw_levels(Box box) {
    for (int quarter = 1; quarter < 4; ++quarter) {
        const auto y = float(box.y + box.h * quarter / 4);
        if (theme().one_bit)
            for (int x = box.x; x < box.x + box.w; x += 8)
                quads_.box(float(x), y, 1, 1, colour(Colour::grid));
        else
            quads_.box(float(box.x), y, float(box.w), 1, colour(Colour::grid), .35f);
    }
}

void Signals::draw_flat(const Place& place, Box spectrum, Box waterfall, const View& view,
                        const Tuned& tuned) {
    recolour();
    on_screen_ = view;
    using enum SignalsLook::Fill;
    const auto fill = [&](Box b, Rgb c) { quads_.box(float(b.x), float(b.y), float(b.w), float(b.h), c); };
    fill(spectrum, colour(Colour::panel));
    // No line has come from here yet: the ground of the waterfall, not a black hole.
    fill(waterfall, theme().one_bit ? paper : waterfall_colours()[1].colour);
    if (look_.grid != SignalsLook::Grid::off) {
        draw_levels(spectrum);
        draw_grid(spectrum, view, .6f);
    }
    quads_.draw(place);
    // Over the grid, as over the walls in 3D: every letter is whole.
    if (theme().rain) rain_.draw(place, spectrum, past(shown_).sending);

    if (spectrum.h && lines_) {
        const Lay lay{.foot = float(spectrum.y + spectrum.h) + 2,
                      .height = float(spectrum.h),
                      .left = float(spectrum.x),
                      .width = float(spectrum.w)};
        if (look_.peaks) {
            if (look_.fill != off && !theme().one_bit)
                held_.draw_body(place, lay, view, table_, Ink::under_peak);
            held_.draw_line(place, lay, view, table_, Ink::peak, 1);
        }
        if (look_.fill != off)
            now_.draw_body(place, lay, view, table_, Ink::under_trace, look_.fill == fading);
        now_.draw_line(place, lay, view, table_, Ink::trace,
                       float(look_.width) + (theme().one_bit ? .6f : .4f));
    }
    if (waterfall.h && lines_) {
        waterfall_.draw(place, waterfall, view, int(lines_ - shown_), look_.moves);
        if (look_.grid == SignalsLook::Grid::both) draw_grid(waterfall, view, .4f);
    }
    // The traces stand two dots below the spectrum's box, so the line does too.
    draw_tuned({spectrum.x, spectrum.y, spectrum.w, spectrum.h ? spectrum.h + 2 : 0}, view, tuned);
    draw_tuned(waterfall, view, tuned);
    quads_.draw(place);
}

void Signals::draw_deep(const Place& place, Box box, const View& view, const Tuned& tuned) {
    recolour();
    on_screen_ = view;
    // From the front it's flat and high, from above deep and low. All of it fits in the box at every tilt.
    const float tilt = float(look_.tilt), h = float(box.h);
    const float left = float(box.x), right = float(box.x + box.w), middle = (left + right) / 2,
                foot = float(box.y + box.h) - 25, height = h * (.79f - .03f * tilt), far = .9f - .05f * tilt,
                climb = h * (.185f + .045f * tilt);
    quads_.box(left, float(box.y), float(box.w), float(box.h), colour(Colour::panel));
    // The box the traces stand in.
    const auto wall = colour(Colour::d3_wall);
    const float strength = theme().one_bit ? 1 : .7f, back_left = middle + (left - middle) * far,
                back_right = middle + (right - middle) * far;
    for (int i = 0; i <= 4; ++i) {
        const float up = float(i) * height / 4, back = foot - climb - up * far;
        quads_.line(left, foot - up, back_left, back, wall, strength);
        quads_.line(right, foot - up, back_right, back, wall, strength);
        quads_.line(back_left, back, back_right, back, wall, strength);
    }
    quads_.draw(place);
    // Never red here, as in OpenX6X00.
    if (theme().rain) deep_rain_.draw(place, box, false);

    if (lines_) {
        const Lay front{.foot = foot, .height = height, .left = left, .width = right - left};
        Lay all = front;
        const int rows = std::clamp(look_.traces, 1, deep_most_);
        // How many lines the moment on the screen is after the last trace that was finished by then.
        const int line = deep_lines_ - int(lines_ - shown_), into = (line % every_ + every_) % every_;
        all.shrink = (1 - far) / float(rows);
        all.rise = climb / float(rows);
        all.first = look_.glide ? float(into) / every_ : 0;
        all.fade = .7f / float(rows + 1);
        deep_.draw_all(place, all, view, table_, rows, (into - line) / every_);
        if (look_.deep_peaks) held_.draw_line(place, front, view, table_, Ink::peak, 1, .55f);
        now_.draw_body(place, front, view, table_, Ink::newest_body);
        if (!theme().one_bit) now_.draw_line(place, front, view, table_, Ink::newest, 5, .3f);
        now_.draw_line(place, front, view, table_, Ink::newest, 2);
    }
    draw_tuned(box, view, tuned);
    quads_.draw(place);
}
}  // namespace ox
