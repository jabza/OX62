#pragma once
// MSG's row on the main screen: the five messages, spoken or in Morse. The page behind each is message.hpp.
#include "../display.hpp"
#include "../their_call.hpp"

namespace ox {
class MessageRow {
public:
    explicit MessageRow(Display& display);
    void follow(bool on_screen);  // before every picture, also with another row
    void covered() { on_screen_ = false; }
    Buttons buttons();
    void shown();  // before every picture with this row: the first time it says what a press does

private:
    enum class Kind { voice, morse, digital, listening };  // what can be sent in this mode
    Kind kind() const;
    Button button(const json& message, Kind kind);
    void follow_stop();

    Display& display_;
    Look messages_, explained_;
    Whom whom_;                // as the buttons show it
    std::string seen_;         // the callsign that was on the screen last
    uint32_t changed_ms_ = 0;  // when that changed before your eyes
    bool on_screen_ = false;
    bool said_ = false;
    int stops_ = 0, ended_ = 0;  // the message whose button says Stop, and the one whose button said it last
    uint32_t ended_ms_ = 0;
};
}  // namespace ox
