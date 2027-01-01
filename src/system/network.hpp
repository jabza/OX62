#pragma once
// Everything under Settings, Connect, Networks: Wi-Fi, the hotspot, the cable, the addresses, the radio's
// name and the country. It follows the settings and keeps NetworkManager in line with them.
#include <map>
#include <string>

#include "address.hpp"
#include "common/settings.hpp"
#include "hotspot.hpp"
#include "kept.hpp"
#include "networks.hpp"
#include "wifi.hpp"

namespace ox::system {
struct CableTimes {
    Millis check{25'000};     // NetworkManager needs this long at most to see if there is internet
    Millis at_start{60'000};  // a cable that was in when the radio started needs no message
};

class Network {
public:
    // changed: "network" or "wifi_networks" is different.
    Network(Bus& bus, Settings& settings, Client& keeper, Kept& kept, Screen& screen,
            std::function<void(const std::string& what)> changed, WifiTimes times = {},
            CableTimes cable_times = {});

    json status() const;
    json wifi_list() const { return wifi_.list(); }
    void scan();
    void join(const json& args);
    void press_button();
    void stop() { wifi_.stop(); }
    void forget(const std::string& name) { wifi_.forget(name); }

    void hotspot(bool on);
    json hotspot_details() const;  // {name, password, address, square_code}

    // What the grid square or the country in the settings comes to: like "GB", or empty.
    void set_country_here(const std::string& code);

private:
    // From worst to best: with two adapters the best one counts.
    struct Cable {
        enum State { none, unplugged, connecting, checking, no_internet, connected } state = none;
        std::string address;
    };

    void follow();
    void tell_soon();
    void apply();
    void apply_radio();
    void apply_country();
    void apply_addresses();
    void apply_name(const std::string& name);
    Cable cable() const;
    void look_at_cable();
    void need_wifi() const;
    void fetch_password();
    void hotspot_changed();
    void start_hotspot();
    FixedAddress fixed(bool wifi) const;

    Loop& loop_;
    Settings& settings_;
    Client& keeper_;  // the Settings service, for the hotspot's password
    Kept& kept_;
    Screen& screen_;
    std::function<void(const std::string&)> changed_;
    Networks networks_;
    Wifi wifi_;
    Hotspot hotspot_;
    Remote supplicant_;
    enum class HotspotStep { off, wanted, starting, on } hotspot_step_ = HotspotStep::off;
    std::string password_;
    std::string country_told_;                           // the country and the adapters it was told to
    std::map<std::string, std::string> addresses_told_;  // what each profile was last asked to have
    Loop::Id soon_ = 0, restart_hotspot_ = 0;
    CableTimes cable_times_;
    bool started_ = false, just_plugged_in_ = false, cable_checked_ = false;
    Loop::Id cable_check_ = 0;
};
}  // namespace ox::system
