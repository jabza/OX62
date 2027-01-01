#pragma once
// What the rows of Settings open and do: the keyboard, a list, a card, a question before a deed.
#include <functional>
#include <memory>
#include <string>

#include "../buttons.hpp"
#include "setting_values.hpp"

namespace ox {
class Display;
struct Known;

// What a press does with a row that isn't just changed. Back brings you back to where you are.
void open_entry(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting,
                const Press& press);

// The button of an action: "Check", "Install", "Reset". opens is for those that open something.
Button action_button(Display& display, SettingValues& values, const Setting& setting,
                     const std::function<void(const Press&)>& opens);

// Something new waits there.
bool has_news(const Setting& setting, const Known& known);

// A question on a card, with Cancel and the deed.
struct Question {
    std::string title, words;
    std::string deed;
    bool danger = false;    // it deletes, or can't be undone
    std::string safe = {};  // Cancel
    int hold_ms = 0;        // so long the deed's button has to be held
};
void ask_first(Display& display, const Question& question, std::function<void(const Press&)> then);
// The question that stands with the setting: its "ask".
void ask_about(Display& display, const Setting& setting, std::function<void(const Press&)> then);
}  // namespace ox
