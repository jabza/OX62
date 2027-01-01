#pragma once
// The System service: what is behind its doors, and how its parts hang together.
#include <memory>
#include <string>

#include "backup.hpp"
#include "bluetooth.hpp"
#include "clock.hpp"
#include "faults.hpp"
#include "firmware.hpp"
#include "gps.hpp"
#include "health.hpp"
#include "network.hpp"
#include "privacy.hpp"
#include "sleep.hpp"
#include "ssh.hpp"
#include "tunnel.hpp"
#include "updates.hpp"

namespace ox::system {
class System {
public:
    System(Bus& bus, const std::string& releases);
    void start() { service_.start(); }

private:
    // MCP hands what it knows to somebody else's computer. It gets what helps to find a fault, and not where
    // you are, your networks, or which devices you have.
    void look_private(const char* what, std::function<json()> fn);
    // An action that a person asks for, at the radio or on the web page. No other service may.
    void change(const char* action, std::function<void(const json&, const Caller&)> fn);
    void offer_networks();
    void offer_bluetooth();
    void offer_clock();
    void offer_updates();
    void offer_backups();
    void offer_the_rest();
    void follow_others();

    Firmware::Parts firmware_parts();
    void all_but_display(std::function<void()> then);
    void switch_off(bool restart);
    json network() const;

    Loop& loop_;
    Service service_;
    Settings settings_;
    Client keeper_, radio_, stations_;  // keeper_ is the Settings service too, for the passwords
    Kept kept_;
    Screen screen_;
    Units units_;
    Remote rauc_;
    json power_;
    bool sending_ = false;

    Privacy privacy_;
    Network network_;
    Bluetooth bluetooth_;
    Ssh ssh_;
    Tunnel tunnel_;
    Clock clock_;
    Gps gps_;
    Trial trial_;
    Updates updates_;
    Firmware firmware_;
    Backup backup_;
    Faults faults_;
    SleepTimer sleep_;
    CardWarning card_warning_;
};
}  // namespace ox::system
