#include "fake_network.hpp"

namespace ox::system {
namespace {
constexpr const char* wsec = "802-11-wireless-security";
}

FakeNetworkManager::FakeNetworkManager(Bus& bus) : fake(bus, nm::manager, "/org/freedesktop") {
    fake.put(nm::root, nm::manager, {{"WirelessEnabled", variant("b", true)}});
    fake.on_set(nm::manager, "WirelessEnabled", [this](const std::string&, const json& on) {
        fake.put(nm::root, nm::manager, {{"WirelessEnabled", variant("b", on)}});
        if (!wifi_.empty()) device_state(wifi_, on ? 30 : 20, 0);
    });
    fake.method(nm::wireless, "RequestScan", "", [this](const std::string&, const json&) {
        log.push_back("scan");
        return json::array();
    });
    fake.method(nm::manager, "AddAndActivateConnection2", "ooa{sv}",
                [this](const std::string&, const json& a) {
                    const std::string profile = save_profile(a.at(0));
                    on_card[profile] = a.at(3).value("persist", variant("s", "disk")).at(1) == "disk";
                    return json::array({profile, activate(profile, a.at(1)), json::object()});
                });
    fake.method(nm::manager, "ActivateConnection", "o", [this](const std::string&, const json& a) {
        return json::array({activate(a.at(0), a.at(1))});
    });
    fake.method(nm::manager, "DeactivateConnection", "", [this](const std::string&, const json& a) {
        log.push_back("deactivate");
        end(a.at(0), wifi_, 30, 39);
        return json::array();
    });
    fake.method(nm::profile, "GetSettings", "a{sa{sv}}", [this](const std::string& path, const json&) {
        json s = settings_.at(path);
        if (s.contains(wsec)) s[wsec].erase("psk");
        return json::array({s});
    });
    fake.method(nm::profile, "Update", "", [this](const std::string& path, const json& a) {
        json s = a.at(0);
        const json& before = settings_.at(path);
        if (s.contains(wsec) && !s[wsec].contains("psk") && before[wsec].contains("psk"))
            s[wsec]["psk"] = before[wsec]["psk"];
        settings_[path] = s;
        on_card[path] = true;
        fake.signal(path, nm::profile, "Updated", "", json::array());
        return json::array();
    });
    fake.method(nm::profile, "Save", "", [this](const std::string& path, const json&) {
        on_card[path] = true;
        return json::array();
    });
    fake.method(nm::profile, "Delete", "", [this](const std::string& path, const json&) {
        settings_.erase(path);
        on_card.erase(path);
        fake.remove(path);
        return json::array();
    });
    fake.method(nm::device, "Reapply", "", [this](const std::string&, const json&) {
        log.push_back("reapply");
        return json::array();
    });
    fake.method(nm::manager + ".AgentManager", "Register", "", [this](const std::string&, const json&) {
        agent_ = fake.caller;
        log.push_back("agent");
        return json::array();
    });
    fake.method(nm::manager + ".AgentManager", "Unregister", "", [this](const std::string&, const json&) {
        agent_.clear();
        log.push_back("no agent");
        return json::array();
    });
}

void FakeNetworkManager::add_wifi(const std::string& interface) {
    const std::string path = nm::root + "/Devices/" + interface;
    if (wifi_.empty()) wifi_ = path;
    fake.put(path, nm::wireless, {{"AccessPoints", variant("ao", json::array())}});
    fake.put(path, nm::device,
             {{"Interface", variant("s", interface)},
              {"DeviceType", variant("u", 2)},
              {"State", variant("u", 30)},
              {"Managed", variant("b", true)},
              {"ActiveConnection", variant("o", "/")},
              {"Ip4Config", variant("o", "/")}});
}

void FakeNetworkManager::add_cable() {
    set_cable(nm::joined);
}

void FakeNetworkManager::set_cable(int state, int connectivity, const std::string& interface) {
    fake.put(
        nm::root + "/IP4Config/9", nm::manager + ".IP4Config",
        {{"AddressData", variant("aa{sv}", json::array({{{"address", variant("s", "192.168.1.60")}}}))}});
    fake.put(nm::root + "/Devices/" + interface, nm::device,
             {{"Interface", variant("s", interface)},
              {"DeviceType", variant("u", 1)},
              {"State", variant("u", state)},
              {"Ip4Connectivity", variant("u", connectivity)},
              {"ActiveConnection", variant("o", "/")},
              {"Ip4Config", variant("o", state == nm::joined ? nm::root + "/IP4Config/9" : "/")}});
}

void FakeNetworkManager::set_way_out(const std::string& type) {
    fake.put(nm::root, nm::manager, {{"PrimaryConnectionType", variant("s", type)}});
}

void FakeNetworkManager::set_routers(std::vector<Router> routers) {
    routers_ = std::move(routers);
    json paths = json::array();
    int n = 0;
    for (const auto& r : routers_) {
        const std::string path = nm::root + "/AccessPoint/" + std::to_string(++n);
        if (r.hidden) continue;
        const unsigned rsn = r.kind == Router::enterprise ? 0x200
                             : r.password.empty()         ? 0
                             : r.wpa3                     ? 0x400
                                                          : 0x100;
        fake.put(path, nm::access_point,
                 {{"Ssid", variant("ay", r.ssid)},
                  {"Strength", variant("y", r.strength)},
                  {"Flags", variant("u", (rsn ? 1 : 0) | (r.button ? 4 : 0))},
                  {"RsnFlags", variant("u", rsn)},
                  {"WpaFlags", variant("u", 0)},
                  {"Frequency", variant("u", 2412)}});
        paths.push_back(path);
    }
    fake.put(wifi_, nm::wireless, {{"AccessPoints", variant("ao", paths)}});
}

void FakeNetworkManager::press(const std::string& ssid) {
    auto routers = routers_;
    for (auto& r : routers) r.button |= r.ssid == ssid;
    set_routers(routers);
}

std::string FakeNetworkManager::save_profile(const json& settings) {
    const std::string path = nm::settings + "/" + std::to_string(next_++);
    settings_[path] = settings;
    on_card[path] = true;
    fake.put(path, nm::profile, {{"Unsaved", variant("b", false)}});
    return path;
}

json FakeNetworkManager::profile(const std::string& ssid) const {
    for (const auto& [path, s] : settings_)
        if (ssid_of(path) == ssid) return s;
    return nullptr;
}

std::string FakeNetworkManager::ssid_of(const std::string& profile) const {
    const auto it = settings_.find(profile);
    return it == settings_.end() ? "" : Networks::text(it->second, "802-11-wireless", "ssid");
}

std::string FakeNetworkManager::joined() const {
    const std::string active = fake.value(wifi_, nm::device, "ActiveConnection");
    if (fake.value(active, nm::active, "State") != nm::activated) return "";
    return ssid_of(fake.value(active, nm::active, "Connection"));
}

const Router* FakeNetworkManager::find(const std::string& ssid) const {
    for (const auto& r : routers_)
        if (r.ssid == ssid) return &r;
    return nullptr;
}

void FakeNetworkManager::device_state(const std::string& device, int state, unsigned reason) {
    const int before = fake.value(device, nm::device, "State");
    fake.put(device, nm::device, {{"State", variant("u", state)}});
    fake.signal(device, nm::device, "StateChanged", "uuu", {state, before, reason});
}

json FakeNetworkManager::activate(const std::string& profile, const std::string& device) {
    log.push_back("join " + ssid_of(profile));
    const std::string active = nm::root + "/ActiveConnection/" + std::to_string(next_++);
    fake.put(active, nm::active,
             {{"Connection", variant("o", profile)}, {"State", variant("u", nm::activating)}});
    fake.put(device, nm::device, {{"ActiveConnection", variant("o", active)}});
    fake.bus().loop().after(Millis(20),
                            [this, active, profile, device] { connect(active, profile, device); });
    return active;
}

void FakeNetworkManager::connect(const std::string& active, const std::string& profile,
                                 const std::string& device) {
    if (!settings_.contains(profile)) return end(active, device, 30, 38);
    const json& s = settings_.at(profile);
    const auto good = [&] {
        fake.put(
            nm::root + "/IP4Config/1", nm::manager + ".IP4Config",
            {{"AddressData", variant("aa{sv}", json::array({{{"address", variant("s", "192.168.1.50")}}}))}});
        fake.put(device, nm::device, {{"Ip4Config", variant("o", nm::root + "/IP4Config/1")}});
        device_state(device, nm::joined, 0);
        fake.put(active, nm::active, {{"State", variant("u", nm::activated)}});
    };
    if (Networks::text(s, "802-11-wireless", "mode") == "ap") return good();
    Router* router = const_cast<Router*>(find(ssid_of(profile)));
    if (!router || (router->hidden && Networks::text(s, "802-11-wireless", "hidden") != "true"))
        return end(active, device, 120, 53);
    if (router->fails_first-- > 0) return end(active, device, 120, 8);
    if (router->kind == Router::silent) return;
    if (Networks::text(s, wsec, "wps-method") == "4") return button_pressed(*router), void(waiting_ = active);
    if (Networks::text(s, wsec, "psk") != router->password) return end(active, device, 120, 7);
    if (router->kind == Router::no_address) return end(active, device, 120, 5);
    good();
}

// As the real one: it asks the agent for the password while the router gives it, and only goes on if the
// agent waits.
void FakeNetworkManager::button_pressed(const Router& router) {
    if (agent_.empty()) return;
    sd_bus_message* m = nullptr;
    sd_bus_message_new_method_call(fake.bus().raw(), &m, agent_.c_str(),
                                   "/org/freedesktop/NetworkManager/SecretAgent",
                                   "org.freedesktop.NetworkManager.SecretAgent", "GetSecrets");
    add_to_message(m, "a{sa{sv}}osasu", {json::object(), "/", wsec, json::array(), 0x9});
    // The answer, if there is one, ends it: it means nobody waits for the button.
    sd_bus_call_async(
        fake.bus().raw(), nullptr, m,
        [](sd_bus_message*, void* data, sd_bus_error*) {
            auto* self = static_cast<FakeNetworkManager*>(data);
            self->log.push_back("agent answered");
            return 0;
        },
        this, 0);
    sd_bus_message_unref(m);
    fake.bus().loop().after(Millis(100), [this, password = router.password] {
        const std::string profile = fake.value(waiting_, nm::active, "Connection");
        settings_[profile][wsec]["psk"] = variant("s", password);
        settings_[profile][wsec].erase("wps-method");
        const json asked = settings_[profile];
        connect(waiting_, profile, wifi_);
        settings_[profile] = asked;
        settings_[profile][wsec]["wps-method"] = variant("u", 4);
    });
}

void FakeNetworkManager::end(const std::string& active, const std::string& device, int state,
                             unsigned reason) {
    device_state(device, state, reason);
    fake.put(active, nm::active, {{"State", variant("u", nm::deactivated)}});
    fake.put(device, nm::device, {{"ActiveConnection", variant("o", "/")}});
    fake.remove(active);
    if (state == 120) device_state(device, 30, 0);
}
}  // namespace ox::system
