#include "network.hpp"

#include <array>

#include <utility>

#include "common/log.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
constexpr size_t password_size = 10;
}

Network::Network(Bus& bus, Settings& settings, Client& keeper, Kept& kept, Screen& screen,
                 std::function<void(const std::string&)> changed, WifiTimes times, CableTimes cable_times)
    : loop_(bus.loop()),
      settings_(settings),
      keeper_(keeper),
      kept_(kept),
      screen_(screen),
      changed_(std::move(changed)),
      networks_(bus),
      wifi_(
          networks_, screen, [this] { tell_soon(); }, times),
      hotspot_(networks_, screen),
      supplicant_(bus, "fi.w1.wpa_supplicant1"),
      cable_times_(cable_times) {
    networks_.on_change([this] { apply(); });
    loop_.after(cable_times_.at_start, [this] {
        started_ = true;
        apply();
    });
    follow();
}

void Network::follow() {
    settings_.on("wifi.", [this](const std::string&, const json&) { apply(); });
    settings_.on("network.", [this](const std::string& name, const json& value) {
        if (name == "network.name") apply_name(value);
        // There is one address to type in, and two connections with the same one would be in each other's
        // way.
        const std::string other = name == "network.wifi_address"    ? "network.cable_address"
                                  : name == "network.cable_address" ? "network.wifi_address"
                                                                    : "";
        if (!other.empty() && value == "hand" && settings_.get(other, std::string("auto")) == "hand")
            settings_.set({{other, "auto"}});
        apply();
    });
    settings_.on("hotspot.", [this](const std::string&, const json&) { hotspot_changed(); });
    keeper_.follow("secrets", [this](const json&) { fetch_password(); });
}

void Network::tell_soon() {
    if (soon_) return;
    soon_ = loop_.after(Millis(20), [this] {
        soon_ = 0;
        changed_("network");
        changed_("wifi_networks");
    });
}

void Network::apply() {
    tell_soon();
    if (!networks_.there()) {
        country_told_.clear();
        addresses_told_.clear();
        return;
    }
    if (hotspot_step_ == HotspotStep::starting && hotspot_.on()) hotspot_step_ = HotspotStep::on;
    if (hotspot_step_ == HotspotStep::on && !hotspot_.on()) {
        hotspot_step_ = HotspotStep::off;  // nobody here did that
        screen_.tell("The hotspot has stopped. Turn it on again.", "warn");
    }
    networks_.choose(settings_.get("wifi.adapter", std::string("built_in")));
    wifi_.set_address(ipv4_settings(fixed(true)));
    apply_radio();
    apply_country();
    apply_addresses();
    look_at_cable();
    if (hotspot_step_ == HotspotStep::wanted) start_hotspot();
}

void Network::apply_radio() {
    const bool want = settings_.get("wifi.on", true) || hotspot_step_ != HotspotStep::off || hotspot_.on();
    const json& manager = networks_.at(nm::root, nm::manager);
    if (manager.contains("WirelessEnabled") && manager["WirelessEnabled"] != want)
        networks_.ask().set(nm::root, nm::manager, "WirelessEnabled", "b", want);
}

// ---- The country, which decides the channels

void Network::set_country_here(const std::string& code) {
    if (code.size() == 2) kept_.set("country", code);
    apply();
}

void Network::apply_country() {
    std::string code = settings_.get("wifi.country", std::string("auto"));
    if (code == "auto") code = kept_.get("country", "");
    if (code.size() != 2) return;  // the driver stays with what is allowed everywhere
    std::string adapters;
    for (const auto& a : networks_.adapters())
        // NetworkManager has the supplicant look after an adapter from the moment it can be used.
        if (a.wifi && networks_.at(a.path, nm::device).value("State", 0) >= nm::can_be_used)
            adapters += " " + a.interface;
    if (code + adapters == country_told_) return;
    country_told_ = code + adapters;
    for (const auto& a : networks_.adapters()) {
        if (!a.wifi) continue;
        supplicant_.call("/fi/w1/wpa_supplicant1", "fi.w1.wpa_supplicant1", "GetInterface", "s",
                         {a.interface}, [this, code](const Reply& r) {
                             if (r.ok)
                                 supplicant_.set(r.value, "fi.w1.wpa_supplicant1.Interface", "Country", "s",
                                                 code);
                         });
    }
}

// ---- Fixed addresses

FixedAddress Network::fixed(bool wifi) const {
    if (settings_.get(wifi ? "network.wifi_address" : "network.cable_address", std::string("auto")) != "hand")
        return {};
    return {settings_.get("network.ip", std::string()), settings_.get("network.gateway", std::string()),
            settings_.get("network.dns", std::string())};
}

void Network::apply_addresses() {
    std::erase_if(addresses_told_,
                  [this](const auto& told) { return !networks_.profiles().count(told.first); });
    for (const auto& [path, profile] : networks_.profiles()) {
        const std::string type = Networks::text(profile, "connection", "type");
        const bool wifi = type == "802-11-wireless";
        if ((!wifi && type != "802-3-ethernet") || Networks::text(profile, "802-11-wireless", "mode") == "ap")
            continue;
        const json want = ipv4_settings(fixed(wifi));
        if (same_ipv4(profile.value("ipv4", json::object()), want) &&
            Networks::text(profile, "ipv6", "method") == "link-local") {
            addresses_told_.erase(path);
            continue;
        }
        // One try for each new address: if NetworkManager doesn't want it, asking again and again won't help.
        if (std::exchange(addresses_told_[path], want.dump()) == want.dump()) continue;
        json settings = profile;
        settings["ipv4"] = want;
        settings["ipv6"] = ipv6_settings();
        networks_.ask().call(
            path, nm::profile, "Update", "a{sa{sv}}", json::array({settings}),
            [this, path = path](const Reply& r) {
                if (!r.ok) return;
                for (const auto& a : networks_.adapters())
                    if (networks_.at(networks_.active_on(a.path), nm::active).value("Connection", "") == path)
                        networks_.ask().call(a.path, nm::device, "Reapply", "a{sa{sv}}tu",
                                             {json::object(), 0, 0});
            });
    }
}

// ---- The cable. NetworkManager.conf decides when it goes before Wi-Fi.

Network::Cable Network::cable() const {
    constexpr int nothing_plugged_in = 20;
    constexpr unsigned leads_to_internet = 4;
    Cable best;
    for (const auto& a : networks_.adapters()) {
        const json& device = networks_.at(a.path, nm::device);
        const int state = device.value("State", 0);
        // Below that NetworkManager leaves it alone.
        if (a.wifi || state < nothing_plugged_in) continue;
        Cable one{Cable::connecting, networks_.address_of(a.path)};
        if (state == nothing_plugged_in)
            one = {Cable::unplugged, ""};
        else if (device.value("Ip4Connectivity", 0u) == leads_to_internet ||
                 device.value("Ip6Connectivity", 0u) == leads_to_internet)
            one.state = Cable::connected;
        else if (state == nm::joined)
            one.state = cable_checked_ ? Cable::no_internet : Cable::checking;
        if (one.state > best.state) best = one;
    }
    return best;
}

void Network::look_at_cable() {
    const Cable now = cable();
    if (now.state <= Cable::unplugged) {
        loop_.cancel(cable_check_);
        cable_check_ = 0;
        cable_checked_ = false;
        just_plugged_in_ = started_;
        return;
    }
    if (now.state < Cable::no_internet) {
        if (now.state == Cable::checking && !cable_check_)
            cable_check_ = loop_.after(cable_times_.check, [this] {
                cable_checked_ = true;
                apply();
            });
        return;
    }
    if (!just_plugged_in_) return;
    just_plugged_in_ = false;
    if (now.state == Cable::connected)
        screen_.tell("Connected by cable.", "ok");
    else
        screen_.tell("The cable works, but there's no internet on it.", "info");
}

// ---- The radio's name

void Network::apply_name(const std::string& name) {
    if (name.empty() || name.size() > 20 ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
        return;
    // The kernel's own file for it. systemd-resolved follows that, and answers to NAME.local.
    const std::string file = place("/proc/sys/kernel/hostname");
    if (read_line(file) == name) return;
    if (!tell_kernel(file, name + "\n")) log_warning("The radio's name couldn't be set");
}

// ---- What people press

void Network::need_wifi() const {
    if (!settings_.get("wifi.on", true)) throw Refused("Turn Wi-Fi on first.");
    if (hotspot_.on()) throw Refused("Turn the hotspot off first.");
}

void Network::scan() {
    if (!settings_.get("wifi.on", true) || hotspot_.on()) return;
    wifi_.scan();
}

void Network::join(const json& args) {
    need_wifi();
    wifi_.join(args.at("name"), args.value("password", ""), args.value("hidden", false));
}

void Network::press_button() {
    need_wifi();
    wifi_.press_button();
}

// ---- The hotspot

void Network::fetch_password() {
    keeper_.change("secret", {{"name", "hotspot.password"}}, [this](const Answer& a) {
        if (!a.ok) return;
        const std::string before = password_;
        password_ = a.value.is_string() ? a.value.get<std::string>() : "";
        if (password_.size() < 8) {
            password_ = random_word(password_size);
            keeper_.change("set_secret", {{"name", "hotspot.password"}, {"value", password_}});
        }
        if (!before.empty() && before != password_) hotspot_changed();
    });
}

// Whoever is on it has to join again with the new name or password.
void Network::hotspot_changed() {
    if (!hotspot_.on() || restart_hotspot_) return;
    restart_hotspot_ = loop_.after(Millis(300), [this] {
        restart_hotspot_ = 0;
        if (hotspot_.on()) hotspot(true);
    });
}

void Network::hotspot(bool on) {
    if (on && !networks_.wifi()) throw Refused("This radio's Wi-Fi isn't working.");
    if (on && password_.empty()) throw Refused("One moment, the settings aren't there yet.");
    wifi_.stop();
    hotspot_step_ = on ? HotspotStep::wanted : HotspotStep::off;
    if (!on) hotspot_.stop();
    apply();
}

void Network::start_hotspot() {
    // Just after Wi-Fi was switched on the adapter needs a moment. apply() comes by again when it's ready.
    const auto adapter = networks_.wifi();
    if (!adapter || networks_.at(adapter->path, nm::device).value("State", 0) < nm::can_be_used) return;
    hotspot_step_ = HotspotStep::starting;
    hotspot_.start(settings_.get("hotspot.name", std::string("x6200")), password_, [this] {
        if (hotspot_step_ == HotspotStep::starting) hotspot_step_ = HotspotStep::off;
        apply();
    });
}

json Network::hotspot_details() const {
    if (password_.empty()) throw Refused("One moment, the settings aren't there yet.");
    const std::string name = settings_.get("hotspot.name", std::string("x6200"));
    return {{"name", name},
            {"password", password_},
            {"address", hotspot_address},
            {"square_code", square_code(name, password_)}};
}

// ---- How it's doing

json Network::status() const {
    json out = {{"state", "off"},
                {"name", ""},
                {"bars", 0},
                {"address", ""},
                {"cable", false},
                {"cable_address", ""},
                {"cable_state", ""},
                {"internet", ""},
                {"hotspot", hotspot_step_ != HotspotStep::off || hotspot_.on()},
                {"radio_name", read_line(place("/proc/sys/kernel/hostname"))}};
    out["adapters"] = json::array();
    for (const auto& a : networks_.adapters())
        if (a.wifi) out["adapters"].push_back({{"value", a.what.id}, {"label", a.what.label}});
    constexpr std::array cable_states = {"none",       "unplugged",   "connecting",
                                         "connecting", "no_internet", "connected"};
    const Cable wire = cable();
    out["cable"] = wire.state >= Cable::checking;
    out["cable_address"] = wire.address;
    out["cable_state"] = cable_states[wire.state];
    const std::string way_out = networks_.at(nm::root, nm::manager).value("PrimaryConnectionType", "");
    if (way_out == "802-3-ethernet") out["internet"] = "cable";
    if (way_out == "802-11-wireless") out["internet"] = "wifi";
    const auto adapter = networks_.wifi();
    if (!adapter)
        out["state"] = "missing";
    else if (hotspot_.on())
        out["state"] = "hotspot", out["name"] = settings_.get("hotspot.name", std::string("x6200")),
        out["address"] = hotspot_address;
    else if (settings_.get("wifi.on", true)) {
        out["state"] = wifi_.progress().job.is_null() ? "not_joined" : "joining";
        for (const auto& row : wifi_.list())
            if (row["joined"]) out["state"] = "joined", out["name"] = row["name"], out["bars"] = row["bars"];
        if (out["state"] == "joined") out["address"] = networks_.address_of(adapter->path);
    }
    out["job"] = wifi_.progress().job;
    out["result"] = wifi_.progress().result;
    return out;
}
}  // namespace ox::system
