#include "settings.hpp"
#include "check.hpp"

using namespace ox;

void settings_test() {
    Loop loop;
    Bus here(loop), there(loop);
    json stored = {{"radio.agc", "auto"}, {"radio.volume", 30}, {"display.theme", "matrix"}};
    Service service(here, "Settings");
    service.look("settings", [&](const json&, const Caller&) -> json { return stored; });
    service.change("set", [&](const json& values, const Caller&) -> json {
        stored.update(values);
        service.changed("settings", values);
        return true;
    });

    Settings settings(there);
    CHECK_EQ(settings.get("radio.volume", 7), 7);
    std::string seen;
    bool ready = false;
    settings.when_ready([&] { ready = settings.get("radio.volume", 0) == 30; });
    settings.on("radio.",
                [&](const std::string& name, const json& value) { seen += name + "=" + value.dump() + " "; });
    loop.after(Millis(30), [&] { service.start(); });  // a service that starts after the one that follows it
    loop.after(Millis(100), [&] { settings.set({{"radio.volume", 31}, {"display.theme", "xiegu"}}); });
    loop.after(Millis(200), [&] { loop.stop(); });
    loop.run();
    CHECK(ready);
    CHECK_EQ(seen, "radio.agc=\"auto\" radio.volume=30 radio.volume=31 ");
    CHECK_EQ(settings.get("radio.volume", 0), 31);
    CHECK_EQ(settings.get("radio.volume", std::string("wrong kind")), "wrong kind");
}
