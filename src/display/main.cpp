#include <cstdlib>
#include <optional>

#include "common/log.hpp"
#include "control.hpp"
#include "display.hpp"
#include "door.hpp"

int main() {
    using namespace ox;
    try {
        const char* pictures = std::getenv("OX62_PICTURES");
        // On a computer everything lies under a folder of its own: tests/run-here.sh.
        const auto where = pictures                   ? Display::Shows::files
                           : std::getenv("OX62_ROOT") ? Display::Shows::computer
                                                      : Display::Shows::radio;
        Loop loop;
        Bus bus(loop);
        Display display(loop, bus, where);
        DisplayDoor door(bus, display);
        std::optional<Control> control;
        if (pictures) control.emplace(loop, display, pictures);
        return loop.run();
    } catch (const std::exception& error) {
        log_warning(error.what());
        return 1;
    }
}
