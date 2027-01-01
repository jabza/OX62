#include <chrono>
#include <filesystem>
#include <fstream>
#include <utility>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/who.hpp"
#include "service.hpp"

namespace ox {
namespace {
constexpr Millis save_after{800};  // so that it's on its way to the card within a second
constexpr Millis try_again_after{10'000};

// These two act for the person. D-Bus lets other services through to Change as well, because they keep
// something here, so each action below says who it's for.
const std::vector<std::string> person{"ox62-display", "ox62-web"};

std::vector<std::string> person_and(std::vector<std::string> users) {
    users.insert(users.end(), person.begin(), person.end());
    return users;
}

std::string until_off_file() {
    return paths::run("settings/until-off.json");
}

// There while RX only is on. Whatever brings older settings back leaves this file alone: yesterday's copy
// after some damage, and going back to the version before, which has settings of its own.
std::string rx_only_file() {
    return paths::data("rx-only");
}
}  // namespace

std::string backup_file(const std::string& name) {
    const std::string file = paths::data("backup/" + name);
    std::filesystem::create_directories(std::filesystem::path(file).parent_path());
    return file;
}

BackupFile::~BackupFile() {
    std::error_code none;
    std::filesystem::remove(path, none);
}

void Syncer::sync() {
    // One that's still running may have begun before the newest change.
    again_ = busy_;
    if (busy_) return;
    busy_ = true;
    running_ = std::async(std::launch::async, [this] {
        sync_to_card(path_);
        loop_.post([this] {
            busy_ = false;
            if (again_) sync();
        });
    });
}

SettingsService::SettingsService(Bus& bus, Store& store)
    : store_(store),
      service_(bus, "Settings"),
      display_(bus, "Display"),
      card_(bus.loop(), store.path() + "-wal"),
      folder_(bus.loop(), paths::data("")) {
    bring_back();
    look();
    change();
    memories();
    backup();
}

SettingsService::~SettingsService() {
    if (store_.unsaved()) save();
}

void SettingsService::look() {
    service_.look("settings", [this](const json&, const Caller&) { return store_.settings(); });
    service_.look("secrets", [this](const json&, const Caller&) { return store_.secrets_set(); });
    service_.look("memories", [this](const json&, const Caller&) { return store_.memories(); });
    service_.look("place", [this](const json&, const Caller&) {
        const json place = store_.kept("place");
        return place.is_null() ? json::object() : place;
    });
    service_.look("kept", [this](const json& args, const Caller&) { return store_.kept(args.at("name")); });
}

void SettingsService::change() {
    service_.change("set", [this](const json& args, const Caller& caller) {
        json values = args;
        if (values.is_object()) values.erase("user");
        for (const auto& [name, value] : values.items())
            only_from(person_and(store_.list().by(name)), caller);
        tell_changed(store_.set(values, !from_web(args, caller)));
        return json();
    });
    service_.change("reset", [this](const json& args, const Caller& caller) {
        only_from({"root"}, caller);
        const std::string prefix = args.at("prefix");
        tell_changed(store_.reset(prefix, true));
        service_.changed("secrets");
        // Yesterday's copy would still have everything in it.
        if (prefix.empty()) forget_copies(store_.path());
        return json();
    });
    service_.change("secret", [this](const json& args, const Caller& caller) {
        // Besides the service it's for, Display may have it, to put it in the field where you change it. The
        // web page may be far away, and in the wrong hands.
        if (from_web(args, caller)) throw Refused("Change this at the radio.");
        std::vector<std::string> users = store_.list().by(args.at("name"));
        users.push_back("ox62-display");
        only_from(users, caller);
        return store_.secret(args.at("name"));
    });
    service_.change("set_secret", [this](const json& args, const Caller& caller) {
        only_from(person_and(store_.list().by(args.at("name"))), caller);
        store_.set_secret(args.at("name"), args.at("value"));
        save_soon();
        service_.changed("secrets");
        return json();
    });
    service_.change("keep", [this](const json& args, const Caller& caller) {
        // Each under its own name, or one that begins with it: "digital", "display.logbook".
        const std::string name = args.at("name");
        if (name == "place") throw Refused("That name can't be used.");
        only_from({"ox62-" + name.substr(0, name.find('.'))}, caller);
        store_.keep(name, args.at("value"));
        save_soon();
        return json();
    });
    service_.change("place", [this](const json& args, const Caller& caller) {
        only_from({"ox62-radio"}, caller);
        store_.keep("place", args);
        save_soon();
        return json();
    });
}

void SettingsService::memories() {
    const auto changed = [this] {
        card_.sync();
        service_.changed("memories");
    };
    service_.listen("memory_add", [this, changed](const json& args, const Caller&) {
        const json added = store_.memory_add(args);
        changed();
        return added;
    });
    service_.change("memory_change", [this, changed](const json& args, const Caller& caller) {
        only_from(person, caller);
        store_.memory_change(args);
        changed();
        return json();
    });
    service_.change("memory_delete", [this, changed](const json& args, const Caller& caller) {
        only_from(person, caller);
        store_.memory_remove(args.at("id"));
        changed();
        return json();
    });
    service_.change("memory_move", [this, changed](const json& args, const Caller& caller) {
        only_from(person, caller);
        store_.memory_move(args.at("id"), args.at("to"));
        changed();
        return json();
    });
}

void SettingsService::backup() {
    service_.change("export", [this](const json& args, const Caller& caller) {
        only_from({"root"}, caller);
        const std::string file = backup_file("settings.db");
        store_.export_to(file, args.at("memories"), args.at("passwords"));
        return json{{"file", file}};
    });
    service_.change("import", [this](const json& args, const Caller& caller) {
        only_from({"root"}, caller);
        const BackupFile file("settings.db");
        const json changed = store_.import_from(file.path, args.value("at_radio", false));
        tell_changed(changed);
        save();
        service_.changed("memories");
        service_.changed("secrets");
        return json();
    });
}

// Some settings go back to their start when the radio is switched off, but not because only this program had
// to start again. The Morse trainer would be off with a hand still on the key, which then transmits.
void SettingsService::bring_back() {
    std::ifstream file(until_off_file());
    const json before = json::parse(file, nullptr, false);
    try {
        if (before.is_object()) store_.set(before, true);
    } catch (const Refused& e) {
        log_warning(until_off_file() + ": " + e.what());
    }
    if (std::filesystem::exists(rx_only_file())) store_.set({{"transmit.rx_only", true}}, true);
    mark_rx_only();
    until_off_ = store_.until_off();
}

void SettingsService::mark_rx_only() {
    std::error_code none;
    if (store_.settings().value("transmit.rx_only", false)) {
        if (!std::ofstream(rx_only_file(), std::ios::app)) not_saved(rx_only_file());
    } else {
        std::filesystem::remove(rx_only_file(), none);
    }
    folder_.sync();
}

void SettingsService::remember() {
    json now = store_.until_off();
    if (now == until_off_) return;
    // In memory, so it costs nothing to do this at once.
    const std::string file = until_off_file(), part = file + ".new";
    std::error_code e;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), e);
    std::ofstream(part) << now.dump();
    std::filesystem::rename(part, file, e);
    if (e) return log_error(file + ": " + e.message());
    until_off_ = std::move(now);
}

void SettingsService::tell_changed(const json& settings) {
    remember();
    // A crash in the next second may lose where a knob was, but not whether the radio can send.
    const auto changes = [&](const char* name) { return settings.contains(name); };
    if (changes("transmit.rx_only")) mark_rx_only();
    if (changes("transmit.rx_only") || changes("transmit.allowed") || changes("web.transmit"))
        save();
    else if (store_.unsaved())
        save_soon();
    if (!settings.empty()) service_.changed("settings", settings);
}

// Counted from the first change, so a knob that keeps turning is still saved every second.
void SettingsService::save_soon() {
    if (!saving_) saving_ = service_.loop().after(save_after, [this] { save(); });
}

void SettingsService::save() {
    service_.loop().cancel(saving_);
    saving_ = 0;
    try {
        store_.save();
        card_.sync();
        told_ = false;
    } catch (const std::exception& e) {
        // Everything goes on working from memory meanwhile.
        not_saved(e.what());
        saving_ = service_.loop().after(try_again_after, [this] { save(); });
    }
}

void SettingsService::not_saved(const std::string& why) {
    log_error("Not saved: " + why);
    if (!std::exchange(told_, true))
        display_.change(
            "tell", {{"text", "Your settings aren't being saved. The card may be full."}, {"kind", "err"}});
}
}  // namespace ox
