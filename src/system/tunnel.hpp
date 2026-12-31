#pragma once
// Away from home: turns the owner's own Cloudflare Tunnel on and off. The Web server asks for it with the
// settings, but only System may start a program.
#include <string>

#include "common/settings.hpp"
#include "units.hpp"

namespace ox::system {
class Tunnel {
public:
    Tunnel(Settings& settings, Client& keeper, Units& units);

private:
    void look();
    Settings& settings_;
    Client& keeper_;
    Units& units_;
    std::string key_;  // the one it runs with
};
}  // namespace ox::system
