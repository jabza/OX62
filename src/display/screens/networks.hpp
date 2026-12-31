#pragma once
// The Wi-Fi networks around: for Settings, and for the first switch-on.
#include <string>

#include "../services.hpp"

namespace ox {
class Display;

// Asks for the password first when it needs one. row is one of System's wifi_networks.
void join(Display& display, const json& row);

// What is happening with that network: "Joined", "Joining", "Try 2 of 3", "Saved", or nothing.
std::string network_words(const json& network, const json& row);
bool is_joining(const json& network, const std::string& name);
// Why there are none in the list.
std::string no_networks(const Look& network, const Look& list);

// Under the list: why yours may not be in it, or why there's no internet although you've joined.
std::string about_networks(const Look& network);

// Looks for networks again now and then, while they're on the screen.
class NetworkSearch {
public:
    void again(Display& display);  // from update()

private:
    uint32_t asked_ = 0;
};
}  // namespace ox
