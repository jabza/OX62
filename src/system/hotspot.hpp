#pragma once
// The radio's own Wi-Fi, for where there is no other. It goes when the radio restarts.
#include <functional>
#include <string>

#include "networks.hpp"
#include "screen.hpp"

namespace ox::system {
class Hotspot {
public:
    Hotspot(Networks& networks, Screen& screen) : networks_(networks), screen_(screen) {}

    // Asked of NetworkManager each time, so it is right also after this service has restarted.
    bool on() const { return !running().empty(); }
    void start(const std::string& name, const std::string& password, std::function<void()> failed);
    void stop();

private:
    std::string running() const;  // the active connection

    Networks& networks_;
    Screen& screen_;
};

constexpr const char* hotspot_address = "10.42.0.1";

// What a phone reads from the square code to join by itself.
std::string square_code(const std::string& name, const std::string& password);
}  // namespace ox::system
