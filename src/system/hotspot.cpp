#include "hotspot.hpp"

namespace ox::system {
namespace {
// 1 or 6, whichever has less going on round it. Never 11: the radio's own clocks disturb it (from OpenX6X00).
int quieter_channel(const std::vector<AccessPoint>& all) {
    int low = 0, middle = 0;
    for (const auto& ap : all) {
        if (ap.mhz >= 2402 && ap.mhz <= 2422) low += ap.strength;
        if (ap.mhz >= 2427 && ap.mhz <= 2447) middle += ap.strength;
    }
    return low < middle ? 1 : 6;
}
}  // namespace

std::string square_code(const std::string& name, const std::string& password) {
    const auto escaped = [](const std::string& text) {
        std::string out;
        for (const char c : text) {
            if (std::string("\\;,:\"").find(c) != std::string::npos) out += '\\';
            out += c;
        }
        return out;
    };
    return "WIFI:T:WPA;S:" + escaped(name) + ";P:" + escaped(password) + ";;";
}

std::string Hotspot::running() const {
    const auto adapter = networks_.wifi();
    if (!adapter) return "";
    const std::string path = networks_.active_on(adapter->path);
    const auto it = networks_.profiles().find(networks_.at(path, nm::active).value("Connection", ""));
    return it != networks_.profiles().end() && Networks::text(it->second, "802-11-wireless", "mode") == "ap"
               ? path
               : "";
}

void Hotspot::start(const std::string& name, const std::string& password, std::function<void()> failed) {
    const auto adapter = networks_.wifi();
    if (!adapter) throw Refused("This radio's Wi-Fi isn't working.");
    const json settings = {
        {"connection",
         {{"id", variant("s", "OX62 hotspot")},
          {"type", variant("s", "802-11-wireless")},
          {"autoconnect", variant("b", false)}}},
        {"802-11-wireless",
         {{"ssid", variant("ay", name)},
          {"mode", variant("s", "ap")},
          {"band", variant("s", "bg")},
          {"channel", variant("u", quieter_channel(networks_.access_points()))}}},
        {"802-11-wireless-security",
         {{"key-mgmt", variant("s", "wpa-psk")},
          {"proto", variant("as", json::array({"rsn"}))},
          {"pairwise", variant("as", json::array({"ccmp"}))},
          {"group", variant("as", json::array({"ccmp"}))},
          {"wps-method", variant("u", 1)},
          {"psk", variant("s", password)}}},
        {"ipv4",
         {{"method", variant("s", "shared")},
          {"address-data", variant("aa{sv}", json::array({{{"address", variant("s", hotspot_address)},
                                                           {"prefix", variant("u", 24)}}}))}}},
        {"ipv6", {{"method", variant("s", "disabled")}}}};
    networks_.ask().call(nm::root, nm::manager, "AddAndActivateConnection2", "a{sa{sv}}ooa{sv}",
                         {settings, adapter->path, "/", {{"persist", variant("s", "volatile")}}},
                         [this, failed](const Reply& r) {
                             if (r.ok) return;
                             screen_.tell("The hotspot couldn't start.", "warn");
                             failed();
                         });
}

void Hotspot::stop() {
    if (const std::string path = running(); !path.empty())
        networks_.ask().call(nm::root, nm::manager, "DeactivateConnection", "o", {path});
}
}  // namespace ox::system
