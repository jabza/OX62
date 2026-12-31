#pragma once
// The jobs in Settings, System that take a while or can't be undone: updates and Xiegu's radio firmware.
// System does the work and says how far it is; here is what the button says and asks meanwhile.
#include <optional>
#include <string>

#include "../buttons.hpp"
#include "setting_values.hpp"

namespace ox {
class Display;
struct Known;

// What button 3 does on that row now. Nothing for a row that always does the same.
std::optional<Button> care_button(Display& display, SettingValues& values, const Setting& setting);
// Whether that row is there now: "Stay on" only while another version would start the next time.
bool care_shown(const Setting& setting, const Known& known);
// "There's no older version on the card."
std::string care_why_not(const Setting& setting, const Known& known);
}  // namespace ox
