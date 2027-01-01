#include "wifi.hpp"

#include <algorithm>
#include <map>

#include "address.hpp"

namespace ox::system {
namespace {
constexpr int tries = 3;
constexpr const char* agent_path = "/org/freedesktop/NetworkManager/SecretAgent";

// What NetworkManager calls its reasons for giving up.
enum Reason {
    no_address = 5,
    no_secrets = 7,
    dropped = 8,
    no_answer = 11,
    no_dhcp_first = 15,
    no_dhcp_last = 17,
    not_there = 53
};

std::string words_for(unsigned reason, const std::string& name) {
    if (reason == no_secrets) return "Couldn't join. Check the password, or move closer.";
    if (reason == dropped || reason == no_answer)
        return "The router didn't answer. Move closer and try again.";
    if (reason == not_there) return "That network isn't in range.";
    if (reason == no_address || (reason >= no_dhcp_first && reason <= no_dhcp_last))
        return "Joined, but the router gave no address.";
    return "Couldn't join " + name + ".";
}

int bars(int percent) {
    return percent > 75 ? 4 : percent > 50 ? 3 : percent > 25 ? 2 : 1;
}

bool is_key(const std::string& password) {
    return password.size() == 64 && password.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}
}  // namespace

struct Wifi::Join {
    std::string name;  // as it is shown
    std::string ssid;  // as it is sent
    json settings;     // a new profile, or null for a saved one
    std::string profile, active;
    int number = 1;
    Millis time{};
    bool longer = false;  // it has the network but no address yet, so it got more time
    Loop::Id timer = 0;
};

Wifi::Wifi(Networks& networks, Screen& screen, std::function<void()> changed, WifiTimes times)
    : networks_(networks),
      screen_(screen),
      changed_(std::move(changed)),
      times_(times),
      ipv4_({{"method", variant("s", "auto")}}) {
    networks_.on_change([this] { look(); });
    networks_.ask().on_signal(nm::device, "StateChanged", [this](const std::string&, const json& v) {
        if (v.at(0) == nm::failed) reason_ = v.at(2);
    });
}

Wifi::~Wifi() {
    if (join_) networks_.ask().bus().loop().cancel(join_->timer);
    networks_.ask().bus().loop().cancel(button_timer_);
    networks_.ask().bus().loop().cancel(sure_timer_);
}

std::vector<std::string> Wifi::saved(const std::string& name) const {
    std::vector<std::string> out;
    for (const auto& [path, profile] : networks_.profiles())
        if (shown(Networks::text(profile, "802-11-wireless", "ssid")) == name &&
            Networks::text(profile, "802-11-wireless", "mode") != "ap" && (!join_ || join_->profile != path))
            out.push_back(path);
    return out;
}

const AccessPoint* Wifi::strongest(const std::vector<AccessPoint>& all, const std::string& name) const {
    const auto it = std::ranges::find_if(all, [&](const AccessPoint& a) { return shown(a.ssid) == name; });
    return it == all.end() ? nullptr : &*it;
}

json Wifi::list() const {
    std::string joined;
    if (const auto adapter = networks_.wifi()) {
        const json& active = networks_.at(networks_.active_on(adapter->path), nm::active);
        const auto it = networks_.profiles().find(active.value("Connection", ""));
        if (active.value("State", 0) == nm::activated && it != networks_.profiles().end())
            joined = shown(Networks::text(it->second, "802-11-wireless", "ssid"));
    }
    std::vector<json> rows;
    std::map<std::string, bool> seen;
    // access_points() has the strongest first, so of several with one name that one counts.
    for (const auto& ap : networks_.access_points()) {
        const std::string name = shown(ap.ssid);
        if (!seen.emplace(name, true).second) continue;
        rows.push_back({{"name", name},
                        {"bars", bars(ap.strength)},
                        {"locked", ap.lock != AccessPoint::Lock::open},
                        {"can_join", ap.lock != AccessPoint::Lock::unsupported},
                        {"saved", !saved(name).empty()},
                        {"joined", name == joined}});
    }
    // One that is saved but out of reach can still be forgotten.
    for (const auto& [path, profile] : networks_.profiles()) {
        const std::string name = shown(Networks::text(profile, "802-11-wireless", "ssid"));
        if (name.empty() || Networks::text(profile, "802-11-wireless", "mode") == "ap" ||
            (join_ && join_->profile == path) || !seen.emplace(name, true).second)
            continue;
        rows.push_back({{"name", name},
                        {"bars", 0},
                        {"locked", true},
                        {"can_join", true},
                        {"saved", true},
                        {"joined", name == joined}});
    }
    std::ranges::stable_sort(rows, std::less(), [](const json& r) {
        return r["joined"] ? 0 : r["saved"] && r["bars"] > 0 ? 1 : r["bars"] > 0 ? 2 : 3;
    });
    return rows;
}

void Wifi::scan() {
    if (const auto adapter = networks_.wifi())
        networks_.ask().call(adapter->path, nm::wireless, "RequestScan", "a{sv}",
                             json::array({json::object()}));
}

void Wifi::join(const std::string& name, const std::string& password, bool hidden) {
    if (name.empty()) throw Refused("Which network?");
    if (!networks_.wifi()) throw Refused("This radio's Wi-Fi isn't working.");
    const auto all = networks_.access_points();
    const AccessPoint* ap = strongest(all, name);
    const auto known = saved(name);
    if (!ap && !hidden && known.empty()) throw Refused("That network isn't in range.");
    if (ap && ap->lock == AccessPoint::Lock::unsupported)
        throw Refused("The radio can't join this kind of network. It needs one with a password only.");
    const bool open = ap ? ap->lock == AccessPoint::Lock::open : password.empty();

    auto join = std::make_unique<Join>();
    join->name = name;
    join->ssid = ap ? ap->ssid : name;
    if (password.empty() && !known.empty()) {
        join->profile = known.front();
        return start(std::move(join));
    }
    if (!open && password.empty()) throw Refused("That network needs a password.");
    if (!open && password.size() < 8) throw Refused("A Wi-Fi password has at least 8 letters.");
    if (!open && password.size() > 63 && !is_key(password))
        throw Refused("A Wi-Fi password has at most 63 letters.");

    join->settings = {{"connection", {{"id", variant("s", name)}, {"type", variant("s", "802-11-wireless")}}},
                      {"802-11-wireless", {{"ssid", variant("ay", join->ssid)}}},
                      {"ipv4", ipv4_},
                      {"ipv6", ipv6_settings()}};
    if (!ap) join->settings["802-11-wireless"]["hidden"] = variant("b", true);
    if (!open)
        join->settings["802-11-wireless-security"] = {
            {"key-mgmt",
             variant("s", ap && ap->lock == AccessPoint::Lock::password_wpa3 ? "sae" : "wpa-psk")},
            {"psk", variant("s", password)},
            {"wps-method", variant("u", 1)}};  // off: asking for a password we have would only take longer
    start(std::move(join));
}

void Wifi::start(std::unique_ptr<Join> join) {
    stop();
    join_ = std::move(join);
    try_join();
}

void Wifi::try_join() {
    const auto adapter = networks_.wifi();
    if (!adapter) return failed("This radio's Wi-Fi isn't working.");
    reason_ = 0;
    join_->active.clear();
    join_->longer = false;
    progress_.result = nullptr;
    progress_.job = {{"what", "join"}, {"name", join_->name}, {"try", join_->number}, {"tries", tries}};
    changed_();

    if (join_->time == Millis(0)) join_->time = times_.one_try;
    join_->timer = networks_.ask().bus().loop().after(join_->time, [this] { too_slow(); });
    const auto all = networks_.access_points();
    const AccessPoint* ap = strongest(all, join_->name);
    const auto answer = [this, number = ++number_](const Reply& r) { on_started(number, r); };
    if (join_->profile.empty())
        // Only in memory until it has worked, so a wrong password isn't kept.
        networks_.ask().call(
            nm::root, nm::manager, "AddAndActivateConnection2", "a{sa{sv}}ooa{sv}",
            {join_->settings, adapter->path, ap ? ap->path : "/", {{"persist", variant("s", "memory")}}},
            answer);
    else
        networks_.ask().call(nm::root, nm::manager, "ActivateConnection", "ooo",
                             {join_->profile, adapter->path, "/"}, answer);
}

void Wifi::on_started(uint64_t number, const Reply& r) {
    if (!join_ || number != number_) {
        // Stopped before NetworkManager had made the new profile, so nobody else would take it away.
        if (r.ok && r.value.is_array()) networks_.ask().call(r.value.at(0), nm::profile, "Delete");
        return;
    }
    if (!r.ok) return failed(words_for(0, join_->name));
    if (r.value.is_array()) {
        join_->profile = r.value.at(0);
        join_->active = r.value.at(1);
    } else {
        join_->active = r.value;
    }
    look();
}

void Wifi::look() {
    if (button_timer_) look_for_button();
    if (join_ && !join_->active.empty()) {
        const int state = networks_.at(join_->active, nm::active).value("State", int(nm::deactivated));
        if (state == nm::activated) return joined();
        if (state == nm::deactivated) return failed(words_for(reason_, join_->name));
    }
    changed_();
}

void Wifi::too_slow() {
    join_->timer = 0;
    const auto adapter = networks_.wifi();
    const int state = adapter ? networks_.at(adapter->path, nm::device).value("State", 0) : 0;
    const bool has_network = state >= nm::getting_address && state < nm::joined;
    if (has_network && !join_->longer) {
        join_->longer = true;
        join_->timer = networks_.ask().bus().loop().after(times_.one_try, [this] { too_slow(); });
        return;
    }
    if (!join_->active.empty())
        networks_.ask().call(nm::root, nm::manager, "DeactivateConnection", "o", {join_->active});
    failed(words_for(has_network ? unsigned(no_address) : unsigned(no_answer), join_->name));
}

void Wifi::failed(const std::string& words) {
    networks_.ask().bus().loop().cancel(join_->timer);
    if (join_->number < tries && networks_.wifi()) {
        ++join_->number;
        return try_join();
    }
    finish(false, words);
}

void Wifi::joined() {
    // An older profile for the same network would be used again one day, with its old password.
    if (!join_->settings.is_null()) {
        for (const auto& path : saved(join_->name)) networks_.ask().call(path, nm::profile, "Delete");
        keep_new_profile();
    }
    finish(true, "Joined " + join_->name + ".");
}

void Wifi::keep_new_profile() {
    join_->settings = nullptr;
    const auto it = networks_.profiles().find(join_->profile);
    if (it == networks_.profiles().end() || !it->second.is_object())
        return networks_.ask().call(join_->profile, nm::profile, "Save");
    // The router's button did its work. Left on, NetworkManager would ask for it again each time the signal
    // is weak. This keeps it on the card too, and the password stays as it is, since none is given here.
    json settings = it->second;
    if (settings.contains("802-11-wireless-security"))
        settings["802-11-wireless-security"]["wps-method"] = variant("u", 1);
    networks_.ask().call(join_->profile, nm::profile, "Update", "a{sa{sv}}", json::array({settings}));
}

void Wifi::finish(bool ok, const std::string& words) {
    stop();
    progress_.result = {{"what", "join"}, {"ok", ok}, {"words", words}};
    screen_.tell(words, ok ? "ok" : "warn");
    changed_();
}

void Wifi::stop() {
    auto& loop = networks_.ask().bus().loop();
    loop.cancel(button_timer_);
    loop.cancel(sure_timer_);
    button_timer_ = sure_timer_ = 0;
    if (agent_) networks_.ask().call(nm::root + "/AgentManager", nm::manager + ".AgentManager", "Unregister");
    agent_.reset();
    ++number_;
    if (join_) {
        loop.cancel(join_->timer);
        // It never worked, so nothing of it stays.
        if (!join_->settings.is_null() && !join_->profile.empty())
            networks_.ask().call(join_->profile, nm::profile, "Delete");
    }
    join_.reset();
    progress_ = {};
    changed_();
}

void Wifi::forget(const std::string& name) {
    if (join_ && join_->name == name) stop();
    const auto known = saved(name);
    if (known.empty()) throw Refused("That network isn't saved.");
    for (const auto& path : known) networks_.ask().call(path, nm::profile, "Delete");
}

// ---- The router's button
//
// It is only pressed after we start looking, and only then does the router say so in what it sends out. So
// this looks again and again until one does. NetworkManager then gets the password from it, as long as
// somebody is there to be asked for one: that's the agent, which never answers.

void Wifi::press_button() {
    if (!networks_.wifi()) throw Refused("This radio's Wi-Fi isn't working.");
    stop();
    agent_ = std::make_unique<Agent>(
        networks_.ask().bus(), agent_path, nm::manager + ".SecretAgent",
        [this](const std::string& member, const json& values, sd_bus_message* call, sd_bus_error* error) {
            return on_agent_call(member, values, call, error);
        });
    networks_.ask().call(nm::root + "/AgentManager", nm::manager + ".AgentManager", "Register", "s",
                         {"org.ox62.System"});
    button_until_ = std::chrono::steady_clock::now() + times_.button;
    progress_.job = {{"what", "button"},
                     {"until", std::time(nullptr) + times_.button / std::chrono::seconds(1)}};
    button_timer_ = networks_.ask().bus().loop().every(times_.button_scan, [this] {
        if (std::chrono::steady_clock::now() > button_until_)
            finish(false, "The router didn't answer. Join with the password instead.");
        else
            scan();
    });
    scan();
    changed_();
}

int Wifi::on_agent_call(const std::string& member, const json& values, sd_bus_message* call,
                        sd_bus_error* error) {
    if (member != "GetSecrets") return sd_bus_reply_method_return(call, nullptr);
    constexpr unsigned button_active = 0x8;
    if (values.at(4).get<unsigned>() & button_active) return 1;
    return sd_bus_error_set(error, "org.freedesktop.NetworkManager.SecretAgent.NoSecrets",
                            "No password here");
}

void Wifi::look_for_button(bool sure) {
    std::vector<AccessPoint> pressed;
    for (auto& ap : networks_.access_points())
        if (ap.button && std::ranges::none_of(pressed, [&](const auto& p) { return p.ssid == ap.ssid; }))
            pressed.push_back(std::move(ap));
    if (pressed.empty()) return;
    // One of them could be somebody waiting for this moment.
    if (pressed.size() > 1)
        return finish(false, "Two routers answered. Wait 2 minutes, or join with the password.");
    auto& loop = networks_.ask().bus().loop();
    if (!sure) {
        if (!sure_timer_)
            sure_timer_ = loop.after(times_.button_sure, [this] {
                sure_timer_ = 0;
                look_for_button(true);
            });
        return;
    }

    loop.cancel(button_timer_);
    button_timer_ = 0;
    join_ = std::make_unique<Join>();
    join_->name = shown(pressed[0].ssid);
    join_->ssid = pressed[0].ssid;
    join_->number = tries;  // the button works once
    join_->time = times_.button_join;
    constexpr unsigned button_method = 4;
    join_->settings = {
        {"connection", {{"id", variant("s", join_->name)}, {"type", variant("s", "802-11-wireless")}}},
        {"802-11-wireless", {{"ssid", variant("ay", join_->ssid)}}},
        {"802-11-wireless-security",
         {{"key-mgmt", variant("s", "wpa-psk")}, {"wps-method", variant("u", button_method)}}},
        {"ipv4", ipv4_},
        {"ipv6", ipv6_settings()}};
    try_join();
}
}  // namespace ox::system
