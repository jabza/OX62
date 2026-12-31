#pragma once
// Settings: five pages of rows, and what's inside each of them. Every row comes from data/settings.json.
#include <memory>
#include <string>

#include "../buttons.hpp"
#include "setting_values.hpp"

namespace ox {
class Display;

// One page of it from anywhere, by its name in data/settings.json: "morse.menu". Back returns to where you
// were.
void open_setting(Display& display, const std::string& name);

void open_inside(Display& display, const std::shared_ptr<SettingValues>& values, const Setting& setting);

// The one on button 1.
Button back_button(Display& display);
}  // namespace ox
