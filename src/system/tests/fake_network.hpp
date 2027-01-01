#pragma once
// A NetworkManager with routers round it that act like real ones: a wrong password, no answer, no address,
// WPS.
#include <map>
#include <string>
#include <vector>

#include "../networks.hpp"
#include "fake.hpp"

namespace ox::system {
struct Router {
    std::string ssid;
    std::string password;  // empty: open
    int strength = 60;
    enum { works, silent, no_address, enterprise } kind = works;
    bool wpa3 = false, button = false, hidden = false;
    int fails_first = 0;  // tries that go wrong before one works
};

class FakeNetworkManager {
public:
    explicit FakeNetworkManager(Bus& bus);

    void add_wifi(const std::string& interface);
    void add_cable();
    // How an adapter for a cable is doing, in NetworkManager's own numbers: a connectivity of 4 is the
    // internet.
    void set_cable(int state, int connectivity = 0, const std::string& interface = "eth0");
    void set_way_out(const std::string& type);  // the kind of connection that carries the internet, or empty
    void set_routers(std::vector<Router> routers);
    void press(const std::string& ssid);  // the button on that router
    std::string save_profile(const json& settings);

    // The one profile for a network, or null.
    json profile(const std::string& ssid) const;
    std::string joined() const;  // the name of the network, or empty
    size_t profiles() const { return settings_.size(); }

    std::vector<std::string> log;  // "join NAME", "scan", "agent", …
    std::map<std::string, bool> on_card;
    Fake fake;

private:
    json activate(const std::string& profile, const std::string& device);
    void connect(const std::string& active, const std::string& profile, const std::string& device);
    void end(const std::string& active, const std::string& device, int state, unsigned reason);
    void device_state(const std::string& device, int state, unsigned reason);
    void button_pressed(const Router& router);
    std::string ssid_of(const std::string& profile) const;
    const Router* find(const std::string& ssid) const;

    std::vector<Router> routers_;
    std::map<std::string, json> settings_;  // with passwords
    std::string wifi_, agent_, waiting_;    // waiting_: the active connection that waits for a button
    int next_ = 1;
};
}  // namespace ox::system
