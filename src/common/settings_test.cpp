#include "settings.hpp"
#include "check.hpp"
#include "help_test.hpp"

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
    std::string begun, inside;
    settings.when_ready([&] {
        ready = settings.get("radio.volume", 0) == 30;
        settings.on("radio.volume",
                    [&](const std::string&, const json& value) { begun += value.dump() + " "; });
    });
    settings.on("display.theme", [&, calls = 0](const std::string&, const json&) mutable {
        if (!calls++)
            for (int i = 0; i < 10; ++i)  // so many that the list of them has to move
                settings.on("radio.volume",
                            [&](const std::string&, const json& value) { inside += value.dump() + " "; });
    });
    settings.on("radio.",
                [&](const std::string& name, const json& value) { seen += name + "=" + value.dump() + " "; });
    loop.after(Millis(30), [&] { service.start(); });  // a service that starts after the one that follows it
    when(
        loop, [&] { return ready; },
        [&] {
            settings.set({{"radio.volume", 31}, {"display.theme", "xiegu"}});
            when(
                loop, [&] { return settings.get("radio.volume", 0) == 31; },
                [&] { loop.after(Millis(50), [&] { loop.stop(); }); });
        });
    loop.run();
    CHECK(ready);
    CHECK_EQ(seen, "radio.agc=\"auto\" radio.volume=30 radio.volume=31 ");
    CHECK_EQ(settings.get("radio.volume", 0), 31);
    // Those that began to follow from inside a call: everything once as well.
    CHECK_EQ(begun, "30 31 ");
    CHECK_EQ(inside.size(), 10 * std::string("30 31 ").size());
    std::string late;
    settings.on("display.",
                [&](const std::string& name, const json& value) { late += name + "=" + value.dump(); });
    CHECK_EQ(late, "display.theme=\"xiegu\"");
    CHECK_EQ(settings.get("radio.volume", std::string("wrong kind")), "wrong kind");
}
