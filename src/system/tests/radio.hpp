#pragma once
// The other OX62 services that System talks to, and a loop that runs until something is so.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "common/bus.hpp"

namespace ox::system {
// Gives what comes next an empty folder of its own for all its files, inside the one that tests/with-bus.sh
// made and clears up. Ends the test when there is none, as it would then write to this computer.
void new_root();
// Runs the loop until it's so, and says whether it came to that in time.
bool until(Loop& loop, const std::function<bool()>& so, Millis limit = Millis(3000));
void wait(Loop& loop, Millis time);

struct FakeRadio {
    FakeRadio(Bus& bus, json settings);
    void set(const json& values);              // as when a person changes a setting
    bool told(const std::string& text) const;  // on the screen

    json settings, secrets = json::object(), codes = json::array();
    std::vector<std::string> tells;
    json power = {{"percent", 80}, {"plugged_in", true}, {"volts", 8.1}, {"volts_in", 13.6}};
    json chip = {{"firmware", "1.0.8"}, {"expected", true}, {"answering", true}};
    std::vector<bool> firmware_mode;  // each time it was asked for
    std::vector<json> asked;          // {service, action, arguments} of everything else

    Service settings_service, display, radio, logbook, digital;
};
}  // namespace ox::system
