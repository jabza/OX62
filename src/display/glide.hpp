#pragma once
// How lists, and text that grows, make room for something new: they glide, as in OpenX6X00.
#include <cstdint>
#include <functional>

#include <lvgl.h>

namespace ox {
class Glide {
public:
    explicit Glide(std::function<void()> step);  // called for each picture on the way, the last one included
    ~Glide();
    Glide(const Glide&) = delete;
    Glide& operator=(const Glide&) = delete;

    void start(int dots);  // from where everything is now. dots: the longest way there is to go
    void stop();
    bool moves() const { return moves_; }
    int left(int way) const;  // how much of a way is still to go now

    // In a test everything is at its end at once, unless the test is about the way there.
    static void in_tests(bool glides);

private:
    void tick();

    std::function<void()> step_;
    lv_timer_t* timer_;
    uint32_t since_ = 0, lasts_ = 0;
    bool moves_ = false;
};
}  // namespace ox
