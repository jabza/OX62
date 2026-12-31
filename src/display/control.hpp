#pragma once
// A socket for tests: presses, turns and pictures, one line each. Its presses count as made at the radio, so
// it only exists when the screen is saved as files (OX62_PICTURES), which never happens on a radio.
#include <string>

#include "display.hpp"

namespace ox {
class Control {
public:
    Control(Loop& loop, Display& display, std::string pictures);
    ~Control();
    Control(const Control&) = delete;
    Control& operator=(const Control&) = delete;

private:
    void read();
    std::string obey(const std::string& line);  // the answer, or nothing when it comes later
    void answer(const std::string& text);

    Loop& loop_;
    Display& display_;
    const std::string pictures_;
    int listening_ = -1, client_ = -1;
    Loop::Id accept_ = 0, watch_ = 0, waiting_ = 0;
    int rested_ = 0;
    std::string typed_;
};
}  // namespace ox
