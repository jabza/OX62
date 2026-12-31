#pragma once
// The radio as a mode needs it: its frequency, mode and filter, with noise reduction, the noise blanker and
// the notch off, as they damage these signals. Radio lays that over the person's own settings, and takes all
// of it away again on give_back(), when this program ends, or when it crashes.
//
// Only for a person, and for the time station. Bands, Weather and MCP have borrowed the radio themselves when
// they ask this service to listen.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::digital {
struct Wanted {
    int64_t hz = 0;
    std::string mode = "usb-d";
    int low_hz = 100, high_hz = 3200;
    bool only_listens = false;  // nothing may be sent meanwhile, and the first touch at the radio ends it
};

class Borrow {
public:
    // there is called each time the radio has got to where it was asked to be. lost when it was taken back or
    // couldn't be had, with why: a sentence.
    Borrow(Bus& bus, std::function<void()> there, std::function<void(const std::string& why)> lost);

    void take(const Wanted& wanted);  // also for something else than before
    void give_back();
    void radio_says(const json& state);  // null while Radio is away

    // It has got there. What Radio says from then on is a person's doing.
    bool is_there() const { return there_; }

private:
    void ask();
    void when_quiet(std::function<void()> fn);
    void set_up(const Wanted& before);
    void lose(const std::string& why);

    Client radio_;
    std::function<void()> arrived_;
    std::function<void(const std::string&)> lost_;
    Wanted wanted_;
    json state_;
    bool wants_ = false, has_ = false, there_ = false;
    std::function<void()> when_quiet_;
    int turn_ = 0, tuned_ = 0;  // answers to an earlier one are too late
};
}  // namespace ox::digital
