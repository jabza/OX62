#include "bluetooth.hpp"

#include <algorithm>
#include <cstdio>

#include "files.hpp"
#include "usb.hpp"

namespace ox::system {
namespace {
constexpr const char* bluez_adapter = "org.bluez.Adapter1";
constexpr const char* bluez_device = "org.bluez.Device1";
constexpr const char* agent_path = "/org/ox62/System/bluetooth";
constexpr const char* unit = "bluetooth.service";

// Only what the radio can use. BlueZ sorts them by the picture a desktop would show.
std::string kind_of(const json& device) {
    const std::string icon = device.value("Icon", "");
    if (icon.starts_with("audio-")) return "headphones";
    if (icon == "input-keyboard") return "keyboard";
    return "";
}
}  // namespace

Bluetooth::Bluetooth(Bus& bus, Settings& settings, Units& units, Screen& screen,
                     std::function<void()> changed, BluetoothTimes times)
    : loop_(bus.loop()),
      settings_(settings),
      units_(units),
      screen_(screen),
      changed_(std::move(changed)),
      times_(times),
      mirror_(bus, "org.bluez", "/", [this] { look(); }),
      agent_(bus, agent_path, "org.bluez.Agent1",
             [this](const std::string& member, const json& values, sd_bus_message* call,
                    sd_bus_error* error) { return on_agent_call(member, values, call, error); }) {
    settings_.on("bluetooth.on", [this](const std::string&, const json& on) { turn(on == true); });
    settings_.on("bluetooth.adapter", [this](const std::string&, const json&) { look(); });
}

void Bluetooth::turn(bool on) {
    if (on == on_) return;
    on_ = on;
    tried_.clear();
    asked_.clear();
    if (on) {
        units_.start(unit);
    } else {
        stop();
        units_.stop(unit);
    }
    look();
}

std::string Bluetooth::adapter() const {
    const std::string chosen = settings_.get("bluetooth.adapter", std::string("built_in"));
    std::string otherwise;
    for (const auto& path : mirror_.all(bluez_adapter)) {
        const std::string id = adapter_of("bluetooth", path.substr(path.rfind('/') + 1)).id;
        if (id == chosen) return path;
        if (otherwise.empty() || id == "built_in") otherwise = path;
    }
    return otherwise;
}

void Bluetooth::look() {
    if (!mirror_.there()) {
        registered_ = false;
        asked_.clear();
    }
    const std::string mine = adapter();
    if (on_ && !mine.empty()) {
        for (const auto& path : mirror_.all(bluez_adapter)) power(path, path == mine);
        if (!registered_) {
            registered_ = true;
            const std::string manager = "org.bluez.AgentManager1";
            mirror_.remote().call("/org/bluez", manager, "RegisterAgent", "os", {agent_path, "DisplayOnly"});
            mirror_.remote().call("/org/bluez", manager, "RequestDefaultAgent", "o", {agent_path});
        }
        connect_known();
    }
    changed_();
}

// An adapter that can't be switched on tells that it tried, which brings us here again. So it's only asked
// once in a while.
void Bluetooth::power(const std::string& path, bool on) {
    if (mirror_.at(path, bluez_adapter).value("Powered", false) == on) {
        asked_.erase(path);
        return;
    }
    const auto asked = asked_.find(path);
    if (asked != asked_.end() && asked->second == on) return;
    asked_[path] = on;
    mirror_.remote().set(path, bluez_adapter, "Powered", "b", on);
    loop_.cancel(power_timer_);
    power_timer_ = loop_.after(times_.power, [this] {
        power_timer_ = 0;
        asked_.clear();
        look();
    });
}

// A keyboard calls the radio by itself when a key is pressed. Many headphones wait to be called.
void Bluetooth::connect_known() {
    if (!mirror_.at(adapter(), bluez_adapter).value("Powered", false)) return;
    for (const auto& path : devices()) {
        const json& d = mirror_.at(path, bluez_device);
        if (!d.value("Paired", false) || d.value("Connected", false) || kind_of(d) != "headphones" ||
            std::ranges::find(tried_, path) != tried_.end())
            continue;
        tried_.push_back(path);
        mirror_.remote().call(path, bluez_device, "Connect");
    }
}

std::vector<std::string> Bluetooth::devices() const {
    std::vector<std::string> out;
    for (const auto& path : mirror_.all(bluez_device))
        if (mirror_.at(path, bluez_device).value("Adapter", "") == adapter() &&
            !kind_of(mirror_.at(path, bluez_device)).empty())
            out.push_back(path);
    return out;
}

std::string Bluetooth::device(const std::string& id) const {
    if (!on_) throw Refused("Turn Bluetooth on first.");
    for (const auto& path : devices())
        if (mirror_.at(path, bluez_device).value("Address", "") == id) return path;
    throw Refused("That device isn't there any more.");
}

bool Bluetooth::is_keyboard(const std::string& id) const {
    return kind_of(mirror_.at(device(id), bluez_device)) == "keyboard";
}

json Bluetooth::status() const {
    json known = json::array(), found = json::array(), adapters = json::array();
    std::string connected;
    for (const auto& path : devices()) {
        const json& d = mirror_.at(path, bluez_device);
        json row = {{"id", d.value("Address", "")},
                    {"name", d.value("Alias", "")},
                    {"kind", kind_of(d)},
                    {"connected", d.value("Connected", false)}};
        const json& battery = mirror_.at(path, "org.bluez.Battery1");
        if (battery.contains("Percentage")) row["battery_percent"] = battery["Percentage"];
        if (row["connected"] == true) connected = row["name"];
        (d.value("Paired", false) ? known : found).push_back(std::move(row));
    }
    for (const auto& path : mirror_.all(bluez_adapter)) {
        const Plugged a = adapter_of("bluetooth", path.substr(path.rfind('/') + 1));
        adapters.push_back({{"value", a.id}, {"label", a.label}});
    }
    const char* state = !on_ ? "off" : adapter().empty() ? "missing" : connected.empty() ? "on" : "connected";
    return {{"state", state},       {"name", connected},    {"devices", known},          {"found", found},
            {"adapters", adapters}, {"job", progress_.job}, {"result", progress_.result}};
}

void Bluetooth::find() {
    if (!on_) throw Refused("Turn Bluetooth on first.");
    if (adapter().empty()) throw Refused("This radio's Bluetooth isn't working.");
    stop();
    mirror_.remote().call(adapter(), bluez_adapter, "StartDiscovery");
    progress_.job = {{"what", "find"}, {"until", std::time(nullptr) + times_.find / std::chrono::seconds(1)}};
    timer_ = loop_.after(times_.find, [this] {
        timer_ = 0;
        stop();
    });
    changed_();
}

void Bluetooth::pair(const std::string& id) {
    const std::string path = device(id);
    stop();
    pairing_ = path;
    progress_.job = {
        {"what", "pair"}, {"id", id}, {"name", mirror_.at(path, bluez_device).value("Alias", "")}};
    changed_();
    mirror_.remote().call(
        path, bluez_device, "Pair", "", json::array(),
        [this, path](const Reply& r) {
            if (pairing_ != path) return;
            if (r.ok || r.error == "org.bluez.Error.AlreadyExists") return after_pairing(path);
            finish(false, "It didn't answer. Put it in pairing mode and try again.");
        },
        times_.pair);
}

void Bluetooth::after_pairing(const std::string& path) {
    // Trusted: it may connect by itself from now on.
    mirror_.remote().set(path, bluez_device, "Trusted", "b", true);
    tried_.push_back(path);
    const std::string name = progress_.job["name"];
    mirror_.remote().call(path, bluez_device, "Connect", "", json::array(),
                          [this, path, name](const Reply& r) {
                              if (pairing_ != path) return;
                              if (r.ok || mirror_.at(path, bluez_device).value("Connected", false))
                                  return finish(true, "Connected to " + name + ".");
                              finish(false, "It didn't answer. Put it in pairing mode and try again.");
                          });
}

void Bluetooth::connect(const std::string& id, bool on) {
    const std::string path = device(id), name = mirror_.at(path, bluez_device).value("Alias", "");
    if (!on) return mirror_.remote().call(path, bluez_device, "Disconnect");
    mirror_.remote().call(path, bluez_device, "Connect", "", json::array(), [this, name](const Reply& r) {
        if (r.ok)
            screen_.tell("Connected to " + name + ".", "ok");
        else
            screen_.tell(name + " didn't answer. Is it switched on?", "warn");
    });
}

void Bluetooth::remove(const std::string& id) {
    mirror_.remote().call(adapter(), bluez_adapter, "RemoveDevice", "o", {device(id)});
}

void Bluetooth::stop() {
    loop_.cancel(timer_);
    timer_ = 0;
    if (mirror_.at(adapter(), bluez_adapter).value("Discovering", false) ||
        (progress_.job.is_object() && progress_.job["what"] == "find"))
        mirror_.remote().call(adapter(), bluez_adapter, "StopDiscovery");
    if (!pairing_.empty() && !mirror_.at(pairing_, bluez_device).value("Paired", false))
        mirror_.remote().call(pairing_, bluez_device, "CancelPairing");
    pairing_.clear();
    if (code_shown_) screen_.code("bluetooth", "", "", 0);
    code_shown_ = false;
    progress_ = {};
    changed_();
}

void Bluetooth::finish(bool ok, const std::string& words) {
    if (ok) pairing_.clear();
    stop();
    progress_.result = {{"what", "pair"}, {"ok", ok}, {"words", words}};
    screen_.tell(words, ok ? "ok" : "warn");
    changed_();
}

// ---- What BlueZ asks while pairing

void Bluetooth::show_code(const std::string& code) {
    code_shown_ = true;
    screen_.code("bluetooth", code, progress_.job.value("name", ""),
                 int(times_.pair / std::chrono::seconds(1)));
}

int Bluetooth::on_agent_call(const std::string& member, const json& values, sd_bus_message* call,
                             sd_bus_error* error) {
    const auto no = [&] {
        return sd_bus_error_set(error, "org.bluez.Error.Rejected", "Nobody asked for this");
    };
    if (member == "Release" || member == "Cancel") return sd_bus_reply_method_return(call, nullptr);

    const std::string path = values.is_array() ? values.at(0) : values;
    const bool ours = !pairing_.empty() && path == pairing_;
    if (member == "AuthorizeService")
        return ours || mirror_.at(path, bluez_device).value("Trusted", false)
                   ? sd_bus_reply_method_return(call, nullptr)
                   : no();
    // The rest only happens while pairing. Someone else's device can't start that.
    if (!ours) return no();
    if (member == "RequestPinCode") {
        const std::string code = random_word(6, "0123456789");
        show_code(code);
        return sd_bus_reply_method_return(call, "s", code.c_str());
    }
    if (member == "DisplayPinCode") show_code(values.at(1));
    // Said again for each key that is typed.
    if (member == "DisplayPasskey" && !code_shown_) {
        char code[16];
        std::snprintf(code, sizeof code, "%06u", values.at(1).get<unsigned>());
        show_code(code);
    }
    if (member == "RequestPasskey") return no();
    return sd_bus_reply_method_return(call, nullptr);
}
}  // namespace ox::system
