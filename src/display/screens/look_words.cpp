#include "look_words.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "../moment.hpp"
#include "../words.hpp"

namespace ox {
static Words none() {
    return {tr("None"), true};
}

// "1 device", "2 devices": both are whole texts, as other languages do more than add a letter.
static Words count_words(const json& rows, const char* one, const char* more) {
    const size_t n = rows.is_array() ? rows.size() : 0;
    if (!n) return none();
    return {tr(n == 1 ? one : more, {std::to_string(n)})};
}

static std::string connected_name(const json& devices) {
    if (devices.is_array())
        for (const json& one : devices)
            if (field(one, "connected", false)) return field(one, "name", "");
    return "";
}

std::string ago(std::time_t time) {
    const double hours = double(utc_now() - time) / 3600;
    if (hours < 1) return tr("Just now");
    if (hours < 2) return tr("1 hour ago");
    if (hours < 24) return tr("{1} hours ago", {number(std::floor(hours))});
    if (hours < 48) return tr("1 day ago");
    return tr("{1} days ago", {number(std::floor(hours / 24))});
}

std::string bytes_words(double bytes) {
    if (bytes >= 1e10) return tr("{1} GB", {number(bytes / 1e9)});
    if (bytes >= 1e9) return tr("{1} GB", {number(bytes / 1e9, 1)});
    if (bytes >= 1e6) return tr("{1} MB", {number(bytes / 1e6)});
    if (bytes <= 0) return "0";
    return tr("under 1 MB");
}

std::string percent_words(const std::string& what, const json& job) {
    const int percent = field(job, "percent", -1);
    return percent < 0 ? what : what + " " + std::to_string(std::min(percent, 100)) + "%";
}

// ---- Connect

static Words wifi(const json& network, const Services&) {
    const std::string state = field(network, "state", "");
    if (state == "joined") return {field(network, "name", "")};
    if (state == "joining") return {tr("Joining")};
    if (state == "hotspot") return {tr("Hotspot on")};
    if (state == "missing") return {tr("Not working"), true};
    if (state == "not_joined") return {tr("Not joined"), true};
    return state.empty() ? not_known() : Words{};
}

static Words networks(const json& rows, const Services&) {
    if (!rows.is_array()) return not_known();
    for (const json& one : rows)
        if (field(one, "joined", false)) return {field(one, "name", "")};
    return count_words(rows, "1 found", "{1} found");
}

static Words cable(const json& network, const Services&) {
    static const std::map<std::string, const char*> words{{"none", "No adapter"},
                                                          {"unplugged", "Not plugged in"},
                                                          {"connecting", "Connecting..."},
                                                          {"no_internet", "No internet"},
                                                          {"connected", "Connected"}};
    const std::string state = field(network, "cable_state", "");
    const auto it = words.find(state);
    return it == words.end() ? not_known() : Words{tr(it->second), state == "none" || state == "unplugged"};
}

// With both, the one that the internet comes through.
static Words address(const json& network, const Services&) {
    const std::string wifi = field(network, "address", ""), wire = field(network, "cable_address", "");
    const bool by_wire = wifi.empty() || field(network, "internet", "") == "cable";
    const std::string& one = by_wire && !wire.empty() ? wire : wifi;
    return one.empty() ? none() : Words{one};
}

static Words bluetooth(const json& look, const Services&) {
    if (field(look, "state", "") == "missing") return {tr("Not working"), true};
    return {connected_name(field(look, "devices"))};
}

static Words bluetooth_devices(const json& look, const Services&) {
    const std::string name = connected_name(field(look, "devices"));
    return name.empty() ? count_words(field(look, "devices"), "1 device", "{1} devices") : Words{name};
}

static Words gps(const json& look, const Services&) {
    const std::string state = field(look, "state", "");
    if (state == "none") return {tr("Not connected"), true};
    if (state == "looking") return {tr("Looking...")};
    if (state == "found") return {field(look, "grid", "")};
    return state.empty() ? not_known() : Words{};
}

static Words position(const json& look, const Services&) {
    const std::string state = field(look, "state", "");
    if (state == "looking") return {tr("Looking...")};
    if (state != "found") return {tr("None yet"), true};
    const int satellites = field(look, "satellites", 0);
    return {satellites == 1
                ? tr("{1}, 1 satellite", {field(look, "grid", "")})
                : tr("{1}, {2} satellites", {field(look, "grid", ""), std::to_string(satellites)})};
}

// Where the name of the row already says what they are.
static Words how_many(const json& rows, const Services&) {
    return count_words(rows, "1", "{1}");
}

static Words devices(const json& rows, const Services&) {
    return count_words(rows, "1 device", "{1} devices");
}

static Words connections(const json& rows, const Services&) {
    return count_words(rows, "1 connection", "{1} connections");
}

// Beside a switch there's no room for "None", and it says nothing new.
template <Words (*of)(const json&, const Services&)>
static Words unless_none(const json& look, const Services& services) {
    return look.is_array() && look.empty() ? Words{} : of(look, services);
}

static Words tunnel(const json& look, const Services&) {
    static const std::map<std::string, const char*> words{
        {"off", "Off"},         {"starting", "Starting"},   {"no_route", "No route yet"},
        {"running", "Running"}, {"refused", "Key refused"}, {"no_internet", "No internet"}};
    const std::string state = field(look, "state", "");
    const auto it = words.find(state);
    return it == words.end() ? not_known() : Words{tr(it->second), state == "off"};
}

// ---- System

static Words clock(const json& look, const Services& services) {
    if (field(look, "set_by", "").empty()) return {tr("Not set"), true};
    return {services.setting("clock.auto", true) ? tr("Automatic") : tr("By hand")};
}

static Words updates(const json& look, const Services&) {
    if (field(look, "ready").is_object() || !field(look, "restart", "").empty()) return {tr("New version")};
    return field(look, "checked", 0.) > 0 ? Words{tr("Up to date")} : Words{tr("Never checked"), true};
}

static Words ox62(const json& look, const Services&) {
    const json& job = field(look, "job");
    if (field(job, "what", "") == "ox62")
        return {
            percent_words(field(job, "step", "") == "install" ? tr("Installing") : tr("Downloading"), job)};
    if (const std::string next = field(look, "restart", ""); !next.empty())
        return {tr("Restart to use {1}", {next})};
    if (const json& ready = field(look, "ready"); ready.is_object())
        return {tr("{1} ready", {field(ready, "version", "")})};
    return {field(look, "ox62", "")};
}

static Words spare(const json& look, const Services&) {
    return {field(field(look, "spare"), "version", "")};
}

static Words firmware(const json& versions, const Services&) {
    const json& look = field(versions, "radio_firmware");
    const json& job = field(look, "job");
    const std::string step = field(job, "step", ""), now = field(look, "version", ""),
                      right = field(look, "right", "");
    if (step == "download") return {percent_words(tr("Downloading"), job)};
    if (job.is_object()) return {percent_words(tr("Writing"), job)};
    if (field(look, "unfinished", false)) return {tr("Not finished")};
    if (now.empty()) return not_known();
    return {right.empty() || now == right ? now : tr("{1}, {2} ready", {now, right})};
}

static Words running(const json& look, const Services&) {
    return {field(look, "ox62", "")};
}

static Words station_lists(const json& look, const Services&) {
    if (field(look, "updating", false)) return {percent_words(tr("Updating"), look)};
    const double made = field(look, "made_time", 0.);
    if (made <= 0) return none();
    const double days = std::floor(double(utc_now() - std::time_t(made)) / 86400);
    return {days < 1   ? tr("Under a day old")
            : days < 2 ? tr("1 day old")
                       : tr("{1} days old", {number(days)})};
}

// When the card breaks, a backup on it is gone as well. So only one that is somewhere else counts.
static Words backup(const json& look, const Services&) {
    const json& files = field(look, "files");
    if (!files.is_array()) return not_known();
    // The last one that left it. System knows it when the stick is gone again, too.
    const json& off_card = field(look, "off_card");
    double newest = field(off_card, "time", 0.);
    bool downloaded = newest > 0 && field(off_card, "how", "") == "download";
    for (const json& one : files) {
        const double time = field(one, "time", 0.);
        if (field(one, "where", "") != "usb" || time <= newest) continue;
        newest = time;
        downloaded = false;
    }
    const std::string when = newest > 0 ? ago(std::time_t(newest)) : "";
    if (downloaded)
        return {when == tr("Just now") ? tr("Downloaded just now") : tr("Downloaded {1}", {when})};
    if (newest > 0) return {when};
    return files.empty() ? Words{tr("Never"), true} : Words{tr("Not off the card yet")};
}

static Words backup_files(const json& look, const Services&) {
    return count_words(field(look, "files"), "1 backup", "{1} backups");
}

static Words about(const json& faults, const Services&) {
    if (!faults.is_array()) return not_known();
    return faults.empty() ? Words{tr("No faults")} : count_words(faults, "1 fault", "{1} faults");
}

static Words fault_list(const json& faults, const Services&) {
    if (!faults.is_array()) return not_known();
    return faults.empty() ? none() : Words{std::to_string(faults.size())};
}

static Words version(const json& look, const Services&) {
    return {field(look, "ox62", "")};
}

static Words volts(const json& power, const Services&) {
    const double volts = field(power, "volts", 0.);
    return volts > 0 ? Words{tr("{1} V", {number(volts, 1)})} : not_known();
}

static Words temperature(const json& look, const Services& services) {
    if (!field(look, "celsius").is_number()) return not_known();
    const double celsius = field(look, "celsius", 0.);
    return {services.setting("system.units", "metric") == "imperial" ? number(celsius * 1.8 + 32) + " °F"
                                                                     : number(celsius) + " °C"};
}

static Words card_space(const json& look, const Services&) {
    return {tr("{1} free", {bytes_words(field(look, "free_bytes", 0.))})};
}

static Words nothing(const json&, const Services&) {
    return {};
}

Words look_words(const std::string& setting, const json& look, const Services& services) {
    using Say = Words (*)(const json&, const Services&);
    static const std::map<std::string, Say> all{
        {"wifi.on", wifi},
        {"wifi.networks", networks},
        {"network.cable", cable},
        {"network.ip", address},
        {"bluetooth.on", bluetooth},
        {"bluetooth.devices", bluetooth_devices},
        {"gps.on", gps},
        {"gps.position", position},
        {"web.on", unless_none<devices>},
        {"web.devices", how_many},
        {"mcp.on", unless_none<connections>},
        {"mcp.list", how_many},
        {"mcp.did", nothing},
        {"tunnel.status", tunnel},
        {"clock.menu", clock},
        {"system.updates", updates},
        {"system.update_install", ox62},
        {"system.update_stay", running},
        {"system.update_back", spare},
        {"system.firmware", firmware},
        {"system.station_lists", station_lists},
        {"system.backup", backup},
        {"system.backup_restore", backup_files},
        {"system.about", about},
        {"system.versions", version},
        {"system.faults", fault_list},
        {"system.battery", volts},
        {"system.temperature", temperature},
        {"system.card_space", card_space},
    };
    const auto it = all.find(setting);
    if (it == all.end()) return {};
    return look.is_null() ? not_known() : it->second(look, services);
}
}  // namespace ox
