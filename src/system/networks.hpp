#pragma once
// What NetworkManager knows: the adapters, the networks in reach, and the saved ones, which it calls
// profiles. Wi-Fi, the hotspot and the addresses all look at this one copy.
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "remote.hpp"
#include "usb.hpp"

namespace ox::system {
namespace nm {
inline const std::string root = "/org/freedesktop/NetworkManager";
inline const std::string manager = "org.freedesktop.NetworkManager";
inline const std::string settings = root + "/Settings";
inline const std::string device = manager + ".Device";
inline const std::string wireless = device + ".Wireless";
inline const std::string access_point = manager + ".AccessPoint";
inline const std::string active = manager + ".Connection.Active";
inline const std::string profile = manager + ".Settings.Connection";
enum ActiveState { activating = 1, activated = 2, deactivating = 3, deactivated = 4 };
enum DeviceState { can_be_used = 30, getting_address = 70, joined = 100, failed = 120 };
}  // namespace nm

struct Adapter {
    std::string path;  // NetworkManager's name for it
    std::string interface;
    bool wifi = false;
    Plugged what;
};

struct AccessPoint {
    std::string path;
    std::string ssid;  // the network's name, as the bytes it sends
    int strength = 0;  // percent
    int mhz = 0;
    enum class Lock { open, password, password_wpa3, unsupported } lock = Lock::open;
    bool button = false;  // somebody has just pressed this router's WPS button
};

class Networks {
public:
    explicit Networks(Bus& bus);

    void on_change(std::function<void()> fn) { followers_.push_back(std::move(fn)); }
    bool there() const { return mirror_.there(); }

    std::vector<Adapter> adapters() const;
    // The Wi-Fi adapter in use: the chosen one, or the built-in one while that isn't plugged in.
    std::optional<Adapter> wifi() const;
    void choose(const std::string& id);

    std::vector<AccessPoint> access_points() const;  // of wifi()

    // Saved networks as NetworkManager keeps them, by path, with types: see variant(). Never with a password.
    const std::map<std::string, json>& profiles() const { return profiles_; }
    // What the profile is about: "802-11-wireless" and so on.
    static std::string text(const json& profile, const std::string& part, const std::string& name);

    // What is running on an adapter: the active connection's path, or nothing.
    std::string active_on(const std::string& adapter) const;
    const json& at(const std::string& path, const std::string& interface) const {
        return mirror_.at(path, interface);
    }
    std::string address_of(const std::string& adapter) const;  // like "192.168.1.50", or empty

    Remote& ask() { return mirror_.remote(); }

private:
    void take();
    void load_profile(const std::string& path);

    Mirror mirror_;
    std::map<std::string, json> profiles_;  // null while its contents are on their way
    std::vector<std::function<void()>> followers_;
    std::string chosen_ = "built_in";
};

// A network's name for people: what isn't proper text is replaced.
std::string shown(const std::string& ssid);
}  // namespace ox::system
