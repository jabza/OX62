#include "glide.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "moment.hpp"

namespace ox {
// As LVGL 8 scrolls in OpenX6X00 (lv_obj_scroll.c): half the screen's height in a second, within these.
constexpr int dots_a_second = 240, shortest_ms = 200, longest_ms = 400;
constexpr uint32_t a_picture_ms = 25;  // so that the last one is right at the end of 200 ms

static bool wanted = true;

void Glide::in_tests(bool glides) {
    wanted = glides;
}

Glide::Glide(std::function<void()> step)
    : step_(std::move(step)),
      timer_(lv_timer_create([](lv_timer_t* t) { static_cast<Glide*>(lv_timer_get_user_data(t))->tick(); },
                             a_picture_ms, this)) {
    lv_timer_pause(timer_);
}

Glide::~Glide() {
    lv_timer_delete(timer_);
}

void Glide::start(int dots) {
    if (!wanted || !dots) return stop();
    since_ = now_ms();
    lasts_ = uint32_t(std::clamp(std::abs(dots) * 1000 / dots_a_second, shortest_ms, longest_ms));
    moves_ = true;
    lv_timer_reset(timer_);
    lv_timer_resume(timer_);
}

void Glide::stop() {
    moves_ = false;
    lv_timer_pause(timer_);
}

// By the clock: when there is no time for all the pictures, it still ends when it should.
void Glide::tick() {
    if (now_ms() - since_ >= lasts_) stop();
    step_();
}

int Glide::left(int way) const {
    if (!moves_) return 0;
    // Fast at first and gently to a stop: LVGL 8's lv_anim_path_ease_out. LVGL 9 has another one of that
    // name.
    const float t = std::min(float(now_ms() - since_) / float(lasts_), 1.f), rest = 1 - t;
    const float gone = 3 * rest * rest * t * 900 / 1024 + 3 * rest * t * t * 950 / 1024 + t * t * t;
    return int(std::lround(float(way) * (1 - gone)));
}
}  // namespace ox
