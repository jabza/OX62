#pragma once
// What stays the same around every screen: the three panels, the frequency bar and the five buttons.
#include "bar.hpp"
#include "buttons.hpp"
#include "known.hpp"
#include "screen.hpp"
#include "top.hpp"

namespace ox {
class Around {
public:
    explicit Around(lv_obj_t* parent);
    // buttons are those of the screen that is open, pressed is the one that's held down, or -1.
    void show(const Services& services, const Known& known, bool keyboard, const Buttons& buttons,
              int pressed, Screen::Around which, const std::optional<Strength>& past = {});
    // past: what the meter said at the moment that is shown, if that isn't now.
    void show_meter(const Services& services, const Known& known, const std::optional<Strength>& past = {});
    bool moves() const { return tone_ >= 0; }  // a light is going out

private:
    BarLook::Morse morse_of(const Services& services, const Known& known);

    lv_obj_t *top_, *middle_;
    int tone_ = -1;  // the tuning bar of the last tone that was heard, and when
    uint32_t tone_ms_ = 0;
    Drawn<StatusLook> status_;
    SignalPanel signal_;
    ClockPanel clock_;
    FrequencyBar bar_;
    std::array<Drawn<ButtonLook>, 5> buttons_;
};
std::string time_text(std::time_t utc, int offset_s, bool twelve_hours);  // "00:14"
}  // namespace ox
