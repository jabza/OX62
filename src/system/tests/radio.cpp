#include "radio.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ox::system {
void new_root() {
    static const char* given = std::getenv("OX62_ROOT");
    if (!given || !*given) {
        std::fputs("Run this with tests/with-bus.sh\n", stderr);
        std::exit(1);
    }
    static const std::string first = given;
    static int count = 0;
    setenv("OX62_ROOT", (first + "/" + std::to_string(++count)).c_str(), 1);
}

bool until(Loop& loop, const std::function<bool()>& so, Millis limit) {
    const auto end = std::chrono::steady_clock::now() + limit;
    while (!so()) {
        if (std::chrono::steady_clock::now() > end) return false;
        sd_event_run(loop.raw(), 5'000);
    }
    return true;
}

void wait(Loop& loop, Millis time) {
    until(loop, [] { return false; }, time);
}

FakeRadio::FakeRadio(Bus& bus, json start)
    : settings(std::move(start)),
      settings_service(bus, "Settings"),
      display(bus, "Display"),
      radio(bus, "Radio"),
      logbook(bus, "Logbook"),
      digital(bus, "Digital") {
    settings_service.look("settings", [this](const json&, const Caller&) { return settings; });
    settings_service.look("secrets", [this](const json&, const Caller&) -> json {
        json out = json::object();
        for (const auto& [name, value] : secrets.items()) out[name] = true;
        return out;
    });
    settings_service.change("set", [this](const json& values, const Caller&) -> json {
        set(values);
        return nullptr;
    });
    settings_service.change("secret", [this](const json& a, const Caller&) -> json {
        return secrets.value(a.at("name").get<std::string>(), json());
    });
    settings_service.change("set_secret", [this](const json& a, const Caller&) -> json {
        secrets[a.at("name").get<std::string>()] = a.at("value");
        settings_service.changed("secrets");
        return nullptr;
    });
    display.change("tell", [this](const json& a, const Caller&) -> json {
        tells.push_back(a.at("text"));
        return nullptr;
    });
    display.change("code", [this](const json& a, const Caller&) -> json {
        codes.push_back(a);
        return nullptr;
    });
    radio.look("power", [this](const json&, const Caller&) { return power; });
    radio.look("chip", [this](const json&, const Caller&) { return chip; });
    radio.change("firmware_mode", [this](const json& a, const Caller&) -> json {
        firmware_mode.push_back(a.at("on"));
        return nullptr;
    });
    settings_service.start();
    display.start();
    radio.start();
}

void FakeRadio::set(const json& values) {
    settings.update(values);
    settings_service.changed("settings", values);
}

bool FakeRadio::told(const std::string& text) const {
    return std::ranges::find(tells, text) != tells.end();
}
}  // namespace ox::system
