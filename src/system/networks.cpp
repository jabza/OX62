#include "networks.hpp"

#include <algorithm>

namespace ox::system {
namespace {
constexpr unsigned device_ethernet = 1, device_wifi = 2;

AccessPoint::Lock lock_of(const json& ap) {
    constexpr unsigned privacy = 0x1, psk = 0x100, enterprise = 0x200, sae = 0x400, owe = 0x800;
    const unsigned rsn = ap.value("RsnFlags", 0u), any = ap.value("WpaFlags", 0u) | rsn;
    // A router that takes both is asked for WPA2, which this Wi-Fi chip is surest of.
    if (any & psk) return AccessPoint::Lock::password;
    if (rsn & sae) return AccessPoint::Lock::password_wpa3;
    if ((any & enterprise) || (rsn & owe) || (ap.value("Flags", 0u) & privacy))
        return AccessPoint::Lock::unsupported;
    return AccessPoint::Lock::open;
}
}  // namespace

std::string shown(const std::string& ssid) {
    return json::parse(json(ssid).dump(-1, ' ', false, json::error_handler_t::replace));
}

Networks::Networks(Bus& bus) : mirror_(bus, nm::manager, "/org/freedesktop", [this] { take(); }) {
    ask().on_signal(nm::profile, "Updated",
                    [this](const std::string& path, const json&) { load_profile(path); });
}

void Networks::take() {
    const auto now = mirror_.all(nm::profile);
    std::erase_if(profiles_, [&](const auto& p) { return std::ranges::find(now, p.first) == now.end(); });
    for (const auto& path : now)
        if (profiles_.try_emplace(path).second) load_profile(path);
    for (const auto& fn : followers_) fn();
}

void Networks::load_profile(const std::string& path) {
    ask().call(
        path, nm::profile, "GetSettings", "", json::array(),
        [this, path](const Reply& r) {
            const auto it = profiles_.find(path);
            if (!r.ok || it == profiles_.end()) return;
            it->second = r.value;
            for (const auto& fn : followers_) fn();
        },
        Millis(25'000), Variants::typed);
}

std::string Networks::text(const json& profile, const std::string& part, const std::string& name) {
    if (!profile.is_object() || !profile.contains(part) || !profile[part].contains(name)) return "";
    const json& value = profile[part][name].at(1);
    return value.is_string() ? value.get<std::string>() : value.dump();
}

std::vector<Adapter> Networks::adapters() const {
    std::vector<Adapter> out;
    for (const auto& path : mirror_.all(nm::device)) {
        const json& d = mirror_.at(path, nm::device);
        const unsigned type = d.value("DeviceType", 0u);
        if (type != device_ethernet && type != device_wifi) continue;
        const std::string interface = d.value("Interface", "");
        out.push_back({path, interface, type == device_wifi, adapter_of("net", interface)});
    }
    return out;
}

std::optional<Adapter> Networks::wifi() const {
    std::optional<Adapter> built_in;
    for (auto& a : adapters()) {
        if (a.wifi && a.what.id == chosen_) return a;
        if (a.wifi && (!built_in || a.what.id == "built_in")) built_in = a;
    }
    return built_in;
}

void Networks::choose(const std::string& id) {
    chosen_ = id;
    const auto mine = wifi();
    for (const auto& a : adapters())
        if (a.wifi && mirror_.at(a.path, nm::device).value("Managed", true) != (a.path == mine->path))
            ask().set(a.path, nm::device, "Managed", "b", a.path == mine->path);
}

std::vector<AccessPoint> Networks::access_points() const {
    std::vector<AccessPoint> out;
    const auto adapter = wifi();
    if (!adapter) return out;
    for (const json& path : at(adapter->path, nm::wireless).value("AccessPoints", json::array())) {
        const json& ap = at(path, nm::access_point);
        constexpr unsigned button_pressed = 0x4;
        AccessPoint a{path,
                      ap.value("Ssid", ""),
                      ap.value("Strength", 0),
                      ap.value("Frequency", 0),
                      lock_of(ap),
                      (ap.value("Flags", 0u) & button_pressed) != 0};
        if (!a.ssid.empty()) out.push_back(std::move(a));
    }
    std::ranges::stable_sort(out, std::greater(), &AccessPoint::strength);
    return out;
}

std::string Networks::active_on(const std::string& adapter) const {
    const std::string path = at(adapter, nm::device).value("ActiveConnection", "/");
    return path == "/" ? "" : path;
}

std::string Networks::address_of(const std::string& adapter) const {
    const std::string config = at(adapter, nm::device).value("Ip4Config", "/");
    const json addresses = at(config, nm::manager + ".IP4Config").value("AddressData", json::array());
    return addresses.empty() ? "" : addresses[0].value("address", "");
}
}  // namespace ox::system
