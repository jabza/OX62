#include "system.hpp"

#include <unistd.h>

#include <cstdlib>

#include "common/log.hpp"
#include "common/who.hpp"
#include "files.hpp"
#include "places.hpp"
#include "reset.hpp"

namespace ox::system {
namespace {
std::string or_else(const char* name, const char* otherwise) {
    const char* value = std::getenv(name);
    return value ? value : otherwise;
}

void by_a_person(const Caller& who) {
    only_from({"ox62-display", "ox62-web"}, who);
}

// For what could leave you with a radio that you can't reach any more, or let a stranger in.
void at_the_radio(const json& a, const Caller& who) {
    if (from_web(a, who)) throw Refused("Change this at the radio.");
}
}  // namespace

System::System(Bus& bus, const std::string& releases)
    : loop_(bus.loop()),
      service_(bus, "System"),
      settings_(bus),
      keeper_(bus, "Settings"),
      radio_(bus, "Radio"),
      stations_(bus, "Stations"),
      screen_(bus),
      units_(bus),
      rauc_(bus, "de.pengutronix.rauc"),
      privacy_(settings_, keeper_),
      network_(bus, settings_, keeper_, kept_, screen_,
               [this](const std::string& what) {
                   service_.changed(what);
                   privacy_.look();
               }),
      bluetooth_(bus, settings_, units_, screen_, [this] { service_.changed("bluetooth"); }),
      ssh_(units_, screen_, [this] { service_.changed("network"); }),
      tunnel_(settings_, keeper_, units_),
      clock_(bus, settings_, kept_, units_, screen_, [this] { service_.changed("clock"); }),
      gps_(loop_, settings_,
           {[this] { service_.changed("gps"); }, [this](double ahead) { clock_.from_gps(ahead); }}),
      trial_(bus, kept_, rauc_, screen_, OX62_VERSION),
      updates_(
          bus, kept_, units_, screen_, trial_, rauc_, OX62_VERSION, releases,
          [this] {
              const bool known = power_.is_object() && power_.value("percent", json()).is_number();
              return Power{known ? power_["percent"].get<double>() : 100,
                           known && power_.value("plugged_in", false)};
          },
          [this] { service_.changed("updates"); }),
      firmware_(loop_, kept_, screen_, firmware_parts(), [this] { service_.changed("versions"); }),
      backup_(
          bus, settings_, kept_, screen_, OX62_VERSION, [this] { service_.changed("backups"); },
          [this] { switch_off(true); }),
      faults_(loop_, screen_, [this] { service_.changed("faults"); }),
      sleep_(
          loop_, settings_, screen_, [this] { return sending_; }, [this] { service_.changed("sleep"); },
          [this] { switch_off(false); }),
      card_warning_(loop_, screen_) {
    offer_networks();
    offer_bluetooth();
    offer_clock();
    offer_updates();
    offer_backups();
    offer_the_rest();
    follow_others();
}

// ---- The other services

void System::follow_others() {
    radio_.follow("power", [this](const json& v) { power_ = v; });
    radio_.follow("state", [this](const json& v) {
        sending_ = v.is_object() && !v.value("sending", json()).is_null();
    });
    radio_.follow("chip", [this](const json& v) {
        const bool answers = v.is_object() && v.value("answering", false);
        firmware_.chip_says(answers ? v.value("firmware", "") : "");
    });
    radio_.follow("wr12", [this](const json& v) {
        const json others = v.is_object() ? v.value("others", json()) : json();
        std::vector<std::string> ports;
        for (const json& port : others)
            if (port.is_string()) ports.push_back(port);
        gps_.not_wr12(ports);
    });
    // Where you are, from the grid square.
    stations_.follow("place", [this](const json& v) {
        if (!v.is_object()) return;
        network_.set_country_here(v.value("cc", ""));
        clock_.set_zone_here(v.value("zone", ""));
    });
    // The rest of a factory reset. The files were done before anything had started.
    settings_.when_ready([this] {
        if (!settings_to_reset()) return;
        keeper_.change("reset", {{"prefix", ""}}, [](const Answer& a) {
            if (a.ok) settings_are_reset();
        });
    });
}

// ---- The doors

void System::look_private(const char* what, std::function<json()> fn) {
    service_.look(what, [fn](const json&, const Caller& who) {
        not_from_mcp(who);
        return fn();
    });
}

void System::change(const char* action, std::function<void(const json&, const Caller&)> fn) {
    service_.change(action, [fn](const json& a, const Caller& who) -> json {
        by_a_person(who);
        fn(a, who);
        return nullptr;
    });
}

json System::network() const {
    json out = network_.status();
    out["ssh"] = ssh_.on();
    out["ssh_root"] = ssh_.root();
    return out;
}

void System::offer_networks() {
    look_private("network", [this] { return network(); });
    look_private("wifi_networks", [this] { return network_.wifi_list(); });
    service_.look("countries", [](const json&, const Caller&) { return countries(); });
    service_.listen("wifi_scan", [this](const json&, const Caller& who) -> json {
        not_from_mcp(who);
        network_.scan();
        return nullptr;
    });
    change("wifi_join", [this](const json& a, const Caller&) { network_.join(a); });
    change("wifi_button", [this](const json&, const Caller&) { network_.press_button(); });
    change("wifi_stop", [this](const json&, const Caller&) { network_.stop(); });
    change("wifi_forget", [this](const json& a, const Caller&) { network_.forget(a.at("name")); });
    change("hotspot", [this](const json& a, const Caller&) { network_.hotspot(a.at("on")); });
    service_.change("hotspot_show", [this](const json& a, const Caller& who) {
        by_a_person(who);
        at_the_radio(a, who);  // it has the password
        return network_.hotspot_details();
    });
    const auto ssh = [this](const char* action, std::function<void(const json&, const std::string&)> fn) {
        change(action, [this, fn](const json& a, const Caller& who) {
            at_the_radio(a, who);
            const json now = network_.status();
            const std::string wifi = now.value("address", ""), cable = now.value("cable_address", "");
            fn(a, cable.empty() ? wifi : cable);
        });
    };
    ssh("ssh", [this](const json& a, const std::string& address) { ssh_.turn(a.at("on"), address); });
    ssh("ssh_root",
        [this](const json& a, const std::string& address) { ssh_.let_root_in(a.at("on"), address); });
    ssh("ssh_show", [this](const json&, const std::string& address) { ssh_.show(address); });
}

void System::offer_bluetooth() {
    look_private("bluetooth", [this] { return bluetooth_.status(); });
    change("bluetooth_find", [this](const json&, const Caller&) { bluetooth_.find(); });
    change("bluetooth_stop", [this](const json&, const Caller&) { bluetooth_.stop(); });
    change("bluetooth_pair", [this](const json& a, const Caller& who) {
        // A keyboard is a hand at the radio. Headphones only listen.
        if (bluetooth_.is_keyboard(a.at("id"))) at_the_radio(a, who);
        bluetooth_.pair(a.at("id"));
    });
    change("bluetooth_connect",
           [this](const json& a, const Caller&) { bluetooth_.connect(a.at("id"), a.value("on", true)); });
    change("bluetooth_remove", [this](const json& a, const Caller&) { bluetooth_.remove(a.at("id")); });
}

void System::offer_clock() {
    look_private("clock", [this] { return clock_.status(); });
    service_.look("time_zones", [](const json&, const Caller&) { return time_zones(); });
    look_private("gps", [this] { return gps_.status(); });
    change("clock_set", [this](const json& a, const Caller&) {
        if (a.contains("unix_ms"))
            clock_.from_phone(a["unix_ms"], a.at("round_trip_ms"));
        else
            clock_.by_hand(a);
    });
    change("clock_from_radio", [this](const json& a, const Caller&) {
        if (a.value("on", true))
            clock_.from_radio();
        else
            clock_.stop_radio();
    });
}

void System::offer_updates() {
    service_.look("updates", [this](const json&, const Caller&) { return updates_.status(); });
    service_.look("versions", [this](const json&, const Caller&) {
        json out = versions();
        out["radio_firmware"] = firmware_.status();
        const json spare = updates_.status()["spare"];
        out["spare"] = spare.is_object() ? spare["version"] : json();
        return out;
    });
    change("update_check", [this](const json&, const Caller&) { updates_.check(true); });
    change("update_install", [this](const json&, const Caller&) { updates_.install(); });
    change("update_stop", [this](const json&, const Caller&) {
        updates_.stop();
        firmware_.stop();
    });
    change("update_stay", [this](const json&, const Caller&) { updates_.stay(); });
    change("update_go_back", [this](const json&, const Caller&) { updates_.go_back(); });
    change("firmware_install", [this](const json& a, const Caller& who) {
        at_the_radio(a, who);
        firmware_.install(a.value("write", false));
    });
}

void System::offer_backups() {
    look_private("backups", [this] { return backup_.list(); });
    change("backup_save", [this](const json&, const Caller&) { backup_.save(); });
    change("backup_restore",
           [this](const json& a, const Caller& who) { backup_.bring_back(a.at("id"), !from_web(a, who)); });
    change("backup_delete", [this](const json& a, const Caller&) { backup_.remove(a.at("id")); });
    change("backup_add", [this](const json& a, const Caller&) { backup_.add(a.at("name")); });
    change("factory_reset", [this](const json& a, const Caller& who) {
        at_the_radio(a, who);
        if (firmware_.writing()) throw Refused("The radio firmware is being written.");
        ask_for_reset(a.at("everything"));
        screen_.tell("Deleting...", "info");
        switch_off(true);
    });
}

void System::offer_the_rest() {
    service_.look("card", [](const json&, const Caller&) { return card(); });
    service_.look("temperature", [](const json&, const Caller&) { return temperature(); });
    service_.look("faults", [this](const json&, const Caller&) { return faults_.list(); });
    service_.look("fault", [this](const json& a, const Caller&) -> json {
        return {{"text", faults_.text(a.at("id"))}};
    });
    // At the Listen door, so that MCP can do it for you: it changes nothing and says nothing private.
    service_.listen("save_report", [this](const json& a, const Caller&) -> json {
        if (firmware_.writing()) throw Refused("The radio firmware is being written.");
        const std::string id = faults_.save(a.is_object() ? a.value("note", "") : "");
        screen_.tell("Report saved. It's in Settings, System, About.", "info");
        return {{"id", id}};
    });
    service_.look("sleep", [this](const json&, const Caller&) { return sleep_.status(); });
    change("stay_on", [this](const json&, const Caller&) { sleep_.stay_on(); });
    change("restart", [this](const json&, const Caller&) { switch_off(true); });
    // Radio too: for POWER, and before the battery is empty.
    service_.change("switch_off", [this](const json&, const Caller&) -> json {
        switch_off(false);
        return nullptr;
    });
}

// ---- Switching off

void System::switch_off(bool restart) {
    if (firmware_.writing()) throw Refused("The radio firmware is being written.");
    if (updates_.status()["job"].is_object()) {
        screen_.tell("Updating. Switching off in a moment.", "info");
        updates_.stop();
    }
    // systemd stops everything in the right order, and each service saves what it has. The very last thing
    // that runs is Radio's ox62-chip-off, which has the chip cut the power.
    if (restart)
        units_.reboot();
    else
        units_.power_off();
}

Firmware::Parts System::firmware_parts() {
    Firmware::Parts parts;
    parts.devices = {or_else("OX62_CHIP", "/dev/i2c-0"), or_else("OX62_STREAM", "/dev/ttyS1")};
    parts.plugged_in = [this] {
        if (power_.is_object() && power_.value("plugged_in", false)) return true;
        // Old firmware, or none, says nothing about the power. That must not be in the way of the right one.
        return !power_.is_object() || !power_.value("percent", json()).is_number();
    };
    parts.make_room = [this](std::function<void(bool)> ready) {
        updates_.stop();
        radio_.change("firmware_mode", {{"on", true}}, [ready](const Answer& a) {
            if (!std::getenv("OX62_ROOT")) sync();
            ready(a.ok);
        });
    };
    parts.back_to_normal = [this] { radio_.change("firmware_mode", {{"on", false}}); };
    parts.all_done = [this] {
        // The chip can cut the power at any moment from now on, so nothing may be writing then.
        all_but_display([] {
            if (std::getenv("OX62_ROOT")) return;
            sync();
            if (!tell_kernel("/proc/sysrq-trigger", "u")) log_warning("The card couldn't be made read-only");
        });
    };
    return parts;
}

void System::all_but_display(std::function<void()> then) {
    const auto left = std::make_shared<int>(0);
    for (const char* name : {"web", "mcp", "usb", "online", "digital", "morse", "scanner", "antenna",
                             "stations", "sound", "radio", "settings"}) {
        ++*left;
        units_.stop(std::string("ox62-") + name + ".service", [left, then](bool) {
            if (--*left == 0) then();
        });
    }
}
}  // namespace ox::system
