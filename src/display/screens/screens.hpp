#pragma once
// Every screen that can be opened from somewhere else. The other levels of an app stay in its own file.
#include <memory>
#include <string>
#include <vector>

#include "icons.hpp"

namespace ox {
class Display;
class Screen;

std::unique_ptr<Screen> make_main_screen(Display& display);
std::unique_ptr<Screen> make_apps_menu(Display& display);
std::unique_ptr<Screen> make_memories(Display& display, const std::string& at);
std::unique_ptr<Screen> make_logbook(Display& display, const std::string& at);
std::unique_ptr<Screen> make_broadcasts(Display& display, const std::string& at);
std::unique_ptr<Screen> make_settings(Display& display, const std::string& at);
// The guide for a new radio. It opens by itself until system.setup_done.
std::unique_ptr<Screen> make_first_set_up(Display& display);

// The apps, in the order of their places on the menu's two pages.
struct App {
    const char* name;  // in org.ox62.Display's state and in display.last_app
    const char *title, *line;
    Icon icon;
    // at is a place in it, by a word the app knows ("recordings" in the Logbook), or empty for its beginning.
    // Nothing yet: its place stays empty.
    std::unique_ptr<Screen> (*make)(Display&, const std::string& at);
    const char* service = "";  // the one it can't do without: "Morse"
};
extern std::vector<App> apps;  // the tests put one in that isn't built yet
bool have_app(const std::string& name);
// "apps" is the menu itself. Nothing for a name that isn't there.
std::unique_ptr<Screen> make_app(Display& display, const std::string& name, const std::string& at = "");
std::string service_of_app(const std::string& name);  // empty for one that has none of its own
}  // namespace ox
