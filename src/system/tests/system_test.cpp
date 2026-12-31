// The whole service, through its doors, among pretend others. The parts have tests of their own.
#include "../system.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>

#include "../files.hpp"
#include "../reset.hpp"
#include "check.hpp"
#include "common/paths.hpp"
#include "fake_network.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;
namespace fs = std::filesystem;

namespace {
void put(const std::string& path, const std::string& text) {
    fs::create_directories(fs::path(path).parent_path());
    std::ofstream(path) << text;
}

// Everything that only the screen and the web page may do.
const std::vector<std::string> changes = {"wifi_join",
                                          "wifi_button",
                                          "wifi_stop",
                                          "wifi_forget",
                                          "hotspot",
                                          "hotspot_show",
                                          "ssh",
                                          "bluetooth_find",
                                          "bluetooth_stop",
                                          "bluetooth_pair",
                                          "bluetooth_connect",
                                          "bluetooth_remove",
                                          "clock_set",
                                          "clock_from_radio",
                                          "update_check",
                                          "update_install",
                                          "update_stop",
                                          "update_go_back",
                                          "update_stay",
                                          "firmware_install",
                                          "backup_save",
                                          "backup_restore",
                                          "backup_delete",
                                          "backup_add",
                                          "factory_reset",
                                          "stay_on",
                                          "switch_off",
                                          "restart"};
const std::vector<std::string> looks = {"network",    "wifi_networks", "countries", "bluetooth", "clock",
                                        "time_zones", "gps",           "updates",   "versions",  "backups",
                                        "card",       "temperature",   "faults",    "sleep"};

// The radio with nothing but OX62 on it: no NetworkManager, no BlueZ, no RAUC.
struct Alone {
    Loop loop;
    Bus theirs{loop}, ours{loop}, asking{loop}, web{loop};
    FakeRadio radio;
    Service stations{theirs, "Stations"}, as_web{web, "Web"};
    json place = nullptr, state = {{"sending", nullptr}};
    std::unique_ptr<System> system;
    Client screen{asking, "System"}, page{web, "System"};

    explicit Alone(const std::string& releases = "", const json& start = json::object())
        : radio(theirs, start) {
        fs::create_directories(system::place("/run"));
        stations.look("place", [this](const json&, const Caller&) { return place; });
        radio.radio.look("state", [this](const json&, const Caller&) { return state; });
        radio.settings_service.change("reset", [this](const json& a, const Caller&) -> json {
            radio.asked.push_back(a);
            return nullptr;
        });
        stations.start();
        as_web.start();
        system = std::make_unique<System>(ours, releases);
        system->start();
    }
    Answer ask(Client& who, Door door, const std::string& what, const json& args = json::object()) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        if (door == Door::look) who.look(what, args, take);
        if (door == Door::listen) who.listen(what, args, take);
        if (door == Door::change) who.change(what, args, take);
        if (door == Door::send) who.send(what, args, take);
        CHECK(until(loop, [&] { return answer.has_value(); }));
        return answer.value_or(Answer{});
    }
    json look(const std::string& what) { return ask(screen, Door::look, what).value; }
    std::string change(const std::string& what, const json& args = json::object()) {
        const Answer a = ask(screen, Door::change, what, args);
        return a.ok ? "" : a.error;
    }
};

void nothing_else_there() {
    Alone w;
    for (const auto& what : looks) CHECK(w.ask(w.screen, Door::look, what).ok);
    CHECK(until(w.loop, [&] { return w.look("network")["state"] == "missing"; }));
    CHECK_EQ(w.look("bluetooth")["state"].get<std::string>(), "off");
    CHECK_EQ(w.look("updates")["ox62"].get<std::string>(), OX62_VERSION);
    // Everything can be asked for, and what can't be done says so in a sentence.
    for (const char* what :
         {"wifi_button", "bluetooth_find", "update_install", "update_go_back", "firmware_install"}) {
        const std::string error = w.change(what);
        CHECK(error.size() > 5 && error.ends_with("."));
    }
    CHECK_EQ(w.change("wifi_stop"), "");
}

// MCP can get in through Look and Listen. Nothing that changes anything may be there.
void which_door() {
    Alone w;
    for (const auto& what : changes)
        for (const Door door : {Door::look, Door::listen, Door::send}) {
            const Answer a =
                w.ask(w.screen, door, what, {{"on", true}, {"id", "x"}, {"name", "x"}, {"everything", true}});
            CHECK(!a.ok && a.error == "That part of the radio isn't answering");
        }
    for (const auto& what : looks) CHECK(!w.ask(w.screen, Door::change, what).ok);
    // And what is there never says a password.
    w.radio.secrets = {{"hotspot.password", "staplestaple"}, {"tunnel.key", "eyJh"}};
    w.radio.settings_service.changed("secrets");
    wait(w.loop, Millis(100));
    for (const auto& what : looks) {
        const std::string all = w.look(what).dump();
        CHECK(all.find("staplestaple") == std::string::npos && all.find("eyJh") == std::string::npos);
    }
}

void only_at_the_radio() {
    Alone w;
    put(system::place("/proc/device-tree/compatible"), "xiegu,x6200");
    for (const auto& [what, args] : std::map<std::string, json>{{"ssh", {{"on", true}}},
                                                                {"firmware_install", {{"write", true}}},
                                                                {"factory_reset", {{"everything", true}}}}) {
        const Answer a = w.ask(w.page, Door::change, what, args);
        CHECK(!a.ok);
        CHECK_EQ(a.error, "Change this at the radio.");
    }
    CHECK(!fs::exists(system::place("/var/lib/system-copies/reset")));
    CHECK(w.ask(w.page, Door::change, "clock_set", {{"date", "2026-12-31"}}).ok);
    CHECK(w.ask(w.page, Door::change, "backup_save").ok);
}

void hostile() {
    Alone w;
    const std::vector<json> odd = {nullptr,
                                   5,
                                   "x",
                                   json::array({1, 2}),
                                   {{"name", 5}, {"id", 7}, {"on", "yes"}},
                                   {{"name", nullptr}, {"id", nullptr}, {"on", nullptr}},
                                   {{"name", "\0\n\xff"}, {"id", std::string(100'000, 'x')}, {"on", false}},
                                   {{"date", 5}, {"unix_ms", "x"}, {"everything", 1}, {"write", 1}}};
    for (const auto& what : changes) {
        if (what == "switch_off" || what == "restart" || what == "factory_reset") continue;
        for (const auto& args : odd) (void)w.ask(w.screen, Door::change, what, args);
    }
    for (const auto& args : odd) CHECK(!w.ask(w.screen, Door::change, "factory_reset", args).ok);
    for (const auto& args : odd) CHECK(!w.ask(w.screen, Door::look, "fault", args).ok);
    CHECK_EQ(w.look("updates")["ox62"].get<std::string>(), OX62_VERSION);  // still there
    CHECK(!fs::exists(system::place("/var/lib/system-copies/reset")));
}

void follows_the_others() {
    Alone w("", {{"clock.zone", "auto"}, {"wifi.country", "auto"}});
    w.place = {{"cc", "JP"}, {"zone", "Asia/Tokyo"}, {"grid", "PM95"}};
    w.stations.changed("place", w.place);
    CHECK(until(w.loop, [&] { return w.look("clock")["zone"] == "Asia/Tokyo"; }));
    CHECK_EQ(Kept().get("country").get<std::string>(), "JP");
    CHECK(until(w.loop, [&] { return w.look("versions")["radio_firmware"]["version"] == "1.0.8"; }));
    CHECK_EQ(w.change("firmware_install"), "This firmware is only for the X6200.");
    // Something odd from another service doesn't stop this one.
    for (const json& odd : {json("x"), json::array(), json(5)}) {
        w.stations.changed("place", odd);
        w.radio.radio.changed("power", odd);
        w.radio.radio.changed("state", odd);
        w.radio.radio.changed("chip", odd);
    }
    wait(w.loop, Millis(50));
    CHECK_EQ(w.look("clock")["zone"].get<std::string>(), "Asia/Tokyo");
}

void switching_off() {
    Alone w;
    FakeSystemd systemd(w.theirs);
    CHECK_EQ(w.change("switch_off"), "");
    CHECK(
        until(w.loop, [&] { return !systemd.log.empty() && systemd.log.back() == "start poweroff.target"; }));
    CHECK_EQ(w.change("restart"), "");
    CHECK(until(w.loop, [&] { return systemd.log.back() == "start reboot.target"; }));
}

// systemd takes the job and does nothing with it, or doesn't take it. Then everything ends at once.
void switching_off_that_hangs() {
    Alone w;
    FakeSystemd systemd(w.theirs);
    {
        Units units(w.ours, Millis(300));
        units.power_off();
        CHECK(until(w.loop, [&] { return !systemd.log.empty() && systemd.log.back() == "PowerOff"; }));
        CHECK_EQ(systemd.log.front(), "start poweroff.target");
    }
    systemd.log.clear();
    systemd.takes_jobs = false;
    Units units(w.ours);
    units.reboot();
    CHECK(until(w.loop, [&] { return !systemd.log.empty() && systemd.log.back() == "Reboot"; }));
}

void factory_reset() {
    {
        Alone w;
        FakeSystemd systemd(w.theirs);
        put(paths::data("web/devices.json"), "[]");
        CHECK_EQ(w.change("factory_reset", {{"everything", false}}), "");
        CHECK(until(w.loop,
                    [&] { return !systemd.log.empty() && systemd.log.back() == "start reboot.target"; }));
        CHECK(fs::exists(paths::data("web/devices.json")));
        wait(w.loop, Millis(100));
        CHECK(w.radio.asked.empty());
    }
    reset_files();  // the next start
    CHECK(!fs::exists(paths::data("web/devices.json")));
    {
        Alone w;
        CHECK(until(w.loop, [&] { return w.radio.asked.size() == 1; }));
        CHECK_EQ(w.radio.asked[0].dump(), R"({"prefix":""})");
        CHECK(until(w.loop, [&] { return !settings_to_reset(); }));
    }
    Alone w;
    wait(w.loop, Millis(200));
    CHECK(w.radio.asked.empty());
}

// The ones that System looks after come and go while it runs.
void everything_there() {
    FakeServer github;
    github.set("/releases", {"[]"});
    Alone w(github.address() + "/releases", {{"bluetooth.on", true}, {"wifi.on", true}});
    FakeSystemd systemd(w.theirs);
    FakeNetworkManager nm(w.theirs);
    nm.add_wifi("wlan0");
    nm.set_routers({{"Garden", "correct horse", 80}});
    CHECK(until(w.loop, [&] { return w.look("wifi_networks").size() == 1; }));
    CHECK_EQ(w.look("network")["state"].get<std::string>(), "not_joined");
    CHECK_EQ(w.change("wifi_join", {{"name", "Garden"}, {"password", "correct horse"}}), "");
    CHECK(until(w.loop, [&] { return w.look("network")["state"] == "joined"; }, Millis(8000)));
    // From now on the network's name and password are private.
    CHECK(until(w.loop, [&] { return read_file(paths::data("system/private-words")) != ""; }));
    CHECK_EQ(w.change("update_check"), "");
    CHECK(until(w.loop, [&] { return w.look("updates")["result"].is_object(); }));
    CHECK(github.requests().size() >= 1 &&
          github.requests()[0].find("OX62/" OX62_VERSION) != std::string::npos);
    CHECK_EQ(w.change("ssh", {{"on", true}}), "");
    CHECK(until(w.loop, [&] { return std::ranges::count(systemd.log, "start dropbear.service") == 1; }));
}
}  // namespace

int main() {
    for (const auto test : {nothing_else_there, which_door, only_at_the_radio, hostile, follows_the_others,
                            switching_off, switching_off_that_hangs, factory_reset, everything_there}) {
        new_root();
        test();
    }
    return checks_failed();
}
