#pragma once
// The three panels along the top of every screen.
#include <array>
#include <string>

#include "draw.hpp"

namespace ox {
struct StatusLook {
    struct Tag {
        std::string text;
        bool on = false;
        bool operator==(const Tag&) const = default;
    };
    std::array<Tag, 6> tags;      // VFO, mode, AGC, PRE, ATT, ATU
    std::array<bool, 6> icons{};  // Wi-Fi, Bluetooth, music, keyboard, GPS, MCP
    bool cable = false;           // a plug in Wi-Fi's place, as the internet comes through a cable
    bool operator==(const StatusLook&) const = default;
};
void draw_status(Canvas& canvas, const StatusLook& look);

struct SignalLook {
    enum class Style { bars, needle, sending } style = Style::bars;
    std::string value;  // at the right, "S7" or "-104.7"
    // The places on the scale in thousandths: 0 at its left, 709 at S9, 1000 at 40 dB over. -1: nothing
    // there.
    int now = 0, peak = -1;
    double watts = 0, swr = 1;
    bool operator==(const SignalLook&) const = default;
};
int signal_place(double dbm);
class SignalPanel : public Drawn<SignalLook> {
public:
    explicit SignalPanel(lv_obj_t* parent);
    void show(SignalLook next);  // the meter moves ten times a second, so only what moved is drawn
};

struct ClockLook {
    std::string battery, time, seconds;
    int full = 0;  // percent
    enum class Power { good, low, plugged_in, not_sure_yet } power = Power::not_sure_yet;
    bool operator==(const ClockLook&) const = default;
};
class ClockPanel : public Drawn<ClockLook> {
public:
    explicit ClockPanel(lv_obj_t* parent);
    void show(ClockLook next);
};
}  // namespace ox
