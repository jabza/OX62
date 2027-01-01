#include "left_alone.hpp"

#include <algorithm>
#include <utility>

#include "moment.hpp"

namespace ox {
constexpr uint32_t a_minute = 60'000;
constexpr uint32_t rest_of_a_turn = 500;  // as in OpenX6X00's src/screen_light.c

void RestOfTouch::begin(const Press& press) {
    if (press.how == How::down) key_ = press.key;  // on the page a press has no end
}

void RestOfTouch::begin(const Turn& turn) {
    knob_ = turn.knob;
    since_ = now_ms();
}

bool RestOfTouch::takes(const Press& press) {
    if (key_ != press.key) return false;
    if (press.how == How::up) key_.reset();
    return true;
}

bool RestOfTouch::takes(const Turn& turn) {
    if (knob_ == turn.knob && now_ms() - since_ < rest_of_a_turn) return true;
    knob_.reset();
    return false;
}

LeftAlone::LeftAlone() : touched_(now_ms()) {}

uint32_t LeftAlone::untouched_ms() const {
    return now_ms() - touched_;
}

void LeftAlone::wake() {
    touched_ = now_ms();
    darkened_ = false;
}

bool LeftAlone::tick(const Wishes& w, bool busy) {
    // What went on already when somebody made it dark doesn't bring the light back. Something new does.
    if (const bool was = std::exchange(was_busy_, busy); busy && !(darkened_ && was)) wake();
    const auto after = [this](int minutes) {
        return minutes > 0 && untouched_ms() >= uint32_t(minutes) * a_minute;
    };
    const Shows before = std::exchange(shows_, darkened_ || after(w.dark_min) ? Shows::dark
                                               : after(w.rain_min)            ? Shows::rain
                                                                              : Shows::screen);
    dimmed_ = after(w.dim_min) && w.dim_to < w.light;
    light_ = shows_ == Shows::dark ? 0 : dimmed_ ? w.dim_to : w.light;
    if (shows_ == Shows::rain && before != Shows::rain) rain_.start(w.slow);
    if (shows_ == Shows::rain) return rain_.move();
    return shows_ != before;
}

void LeftAlone::show_the_screen() {
    shows_ = Shows::screen;
    dimmed_ = false;
}

// Talking and Stop work at once, and so does the volume, because you want that without looking.
bool LeftAlone::wakes(const Press& press, bool stops) {
    const bool was = asleep(press.at_radio);
    wake();
    if (stops || press.key == Key::talk || press.key == Key::volume) return false;
    if (waker_.takes(press)) return true;
    if (!was) return false;
    show_the_screen();
    waker_.begin(press);
    return true;
}

bool LeftAlone::wakes(const Turn& turn) {
    const bool was = asleep(turn.at_radio);
    wake();
    if (turn.knob == Knob::volume) return false;
    if (waker_.takes(turn)) return true;
    if (!was) return false;
    show_the_screen();
    waker_.begin(turn);
    return true;
}

bool LeftAlone::wakes(bool at_radio) {
    const bool was = asleep(at_radio);
    wake();
    if (was) show_the_screen();
    return was;
}
}  // namespace ox
