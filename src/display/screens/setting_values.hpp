#pragma once
// What the rows of Settings are set to, what they say, and how they are changed. All its open pages share
// one, so that each service is asked once.
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../services.hpp"
#include "look_words.hpp"
#include "settings_file.hpp"

namespace ox {
class Display;

// How wide the value beside a slider can become, in dots.
int widest_value(const Setting& setting);

class SettingValues {
public:
    explicit SettingValues(Display& display) : display_(display) {}

    const Look& look(const std::string& service, const std::string& what);

    json now(const Setting& setting);                 // null while nobody has said
    Words says(const Setting& setting);               // at the right of its row
    std::string words_of(const Setting& setting);     // of its value: "100 Hz", "Off", "Ham bands"
    std::string why_not(const Setting& setting);      // why it can't be changed now, or nothing
    bool shown(const Setting& setting) const;         // some are only for one mode, or not built yet
    bool as_new(const Setting& setting);              // it has its first value
    static bool has_default(const Setting& setting);  // the Default button puts it back

    struct Choice {
        json value;
        std::string label;
    };
    std::vector<Choice> choices(const Setting& setting);
    // The lowest and the highest of a slider, which may depend on another one.
    std::pair<double, double> ends(const Setting& setting);

    // What lets the radio send more is changed at the radio, and that is said here when it's tried from the
    // web page. Settings and System refuse it as well.
    bool may(const Setting& setting, const json& value, bool at_radio);
    void set(const Setting& setting, const json& value, bool at_radio);
    // Asks the service for what an action does.
    void act(const Setting& setting, bool at_radio, const json& more = json::object());

private:
    Words filled(const std::string& pattern);
    Words asked(const Setting& setting);
    bool is(const json& need);

    Display& display_;
    std::map<std::pair<std::string, std::string>, std::unique_ptr<Look>> looks_;
};
}  // namespace ox
