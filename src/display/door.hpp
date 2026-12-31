#pragma once
// org.ox62.Display: what other services and the web page can ask of the screen.
#include "common/bus.hpp"
#include "display.hpp"

namespace ox {
class DisplayDoor {
public:
    DisplayDoor(Bus& bus, Display& display);

private:
    json state() const;
    json code(const json& args);
    Service service_;
    Display& display_;
    std::string code_kind_;  // of the one on the screen: "web", "mcp", "bluetooth" or "ssh"
};
}  // namespace ox
