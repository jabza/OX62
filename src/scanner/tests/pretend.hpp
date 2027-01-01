#pragma once
// The other services as far as this one needs them, all on the test's own loop, with a small world around the
// radio: who talks where, as the signal meter and the spectrum show it. Radio's own rules are in here as they
// are in docs/services.md.
#include <ctime>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "common/bus.hpp"
#include "common/paths.hpp"
#include "common/ring.hpp"
#include "scanner/tests/air.hpp"
#include "sound/wav.hpp"
#include "until.hpp"

namespace ox::scanner {
struct Talk {
    int64_t hz;
    double dbm;
    bool thin = false;  // a carrier, and no voice
};

// What the radio hears. Noise is -115 dBm in the meter.
struct World {
    std::vector<Talk> talks;
    double meter(int64_t hz) const {
        double dbm = -115;
        for (const Talk& t : talks)
            if (std::abs(t.hz - hz) < 1500) dbm = std::max(dbm, t.dbm);
        return dbm;
    }
    Line picture(double centre, double span) const {
        air::Air a;
        a.seed = static_cast<unsigned>(rand());
        a.noise = [this](double hz) {
            double dbm = -120;
            for (const Talk& t : talks)
                if (!t.thin && std::abs(static_cast<double>(t.hz) - hz) < 2500)
                    dbm = std::max(dbm, t.dbm - 8);
            return dbm;
        };
        for (const Talk& t : talks)
            if (t.thin) a.carriers.push_back({static_cast<double>(t.hz), t.dbm});
        return air::Maker(a, span).look(centre);
    }
};

struct PretendRadio {
    PretendRadio(Loop& l, World& w) : loop(l), world(w), ring(paths::run("spectrum"), 512, 64) {
        start();
        meter = loop.every(Millis(25), [this] { read(); });
        pictures = loop.every(Millis(20), [this] { show(); });
    }
    ~PretendRadio() {
        loop.cancel(meter);
        loop.cancel(pictures);
    }

    void start() {
        bus = std::make_unique<Bus>(loop);
        me = std::make_unique<Service>(*bus, "Radio");
        me->look("state", [this](const json&, const Caller&) { return state; });
        me->look("meter", [this](const json&, const Caller&) { return json(); });
        me->look("power", [this](const json&, const Caller&) { return power; });
        for (const char* action : {"tune", "receive", "borrow", "give_back"})
            me->listen(action, [this, action = std::string(action)](const json& a, const Caller& c) -> json {
                calls.push_back({action, a});
                if (const auto no = refuses.find(action); no != refuses.end()) throw Refused(no->second);
                do_it(action, a, c);
                me->changed("state", state);
                return nullptr;
            });
        for (const char* action : {"start", "morse", "tune_atu"})
            me->send(action, [this](const json&, const Caller&) -> json {
                ++sent;
                return nullptr;
            });
        me->start();
    }
    // It crashed, and systemd starts it again.
    void stop() {
        me.reset();
        bus.reset();
        over = json::object();
        by.clear();
        state["borrowed"] = nullptr;
        state.update(own);
    }

    void do_it(const std::string& action, const json& a, const Caller& c) {
        const bool borrower = !by.empty() && c.name == by;
        if (action == "borrow") {
            if (!by.empty() && !borrower) throw Refused("Something else is using the radio.");
            if (borrower) give_back(false);
            by = c.name;
            hold = a;
            own = {{"hz", state["hz"]}, {"mode", state["mode"]}};
            state["borrowed"] = {{"by", "scanner"}, {"why", a.at("why")}};
        } else if (action == "give_back") {
            if (!borrower) throw Refused("You haven't borrowed the radio.");
            give_back(a.value("stay", false));
        } else if (action == "receive") {
            if (!borrower) throw Refused("Borrow the radio first.");
            over.update(a);
        } else {
            state.update(a);
            tuned = 0;
            if (!borrower) own = {{"hz", state["hz"]}, {"mode", state["mode"]}};
        }
    }
    void give_back(bool stay) {
        if (stay)
            own = {{"hz", state["hz"]}, {"mode", state["mode"]}};
        else
            state.update(own);
        by.clear();
        hold = nullptr;
        over = json::object();
        state["borrowed"] = nullptr;
        tuned = 0;
    }
    // A hand on the knob.
    void person_tunes(int64_t hz, const std::string& mode = "") {
        state["hz"] = hz;
        if (!mode.empty()) state["mode"] = mode;
        tuned = 0;
        me->changed("state", state);
    }
    void set(const json& changes) {
        state.update(changes);
        me->changed("state", state);
    }

    bool quiet() const {
        return !hold.is_null() && (!hold.value("speaker", true) || over.value("radio.volume", 30) == 0);
    }
    void read() {
        if (!me || !answers || ++tuned < 2) return;  // the first after it was tuned is an old one
        const auto hz = state["hz"].get<int64_t>();
        me->changed("meter", {{"n", ++n}, {"hz", hz}, {"dbm", world.meter(hz) + (n % 3) - 1}});
    }
    void show() {
        if (!me || !answers) return;
        const double span = over.value("radio.zoom", 4) == 1 ? 384'000 : 96'000;
        Line l = world.picture(state["hz"].get<double>(), span);
        for (float& v : l.db) v -= static_cast<float>(10 * std::log10(span / 512 / 375));  // as Radio does
        ring.write(0, l.centre_hz, l.span_hz, false, l.db.data());
    }
    int count(const std::string& action) const {
        int found = 0;
        for (const auto& [name, args] : calls) found += name == action;
        return found;
    }

    Loop& loop;
    World& world;
    RingWriter ring;
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Service> me;
    json state{{"hz", 14'200'000}, {"mode", "usb"},      {"low_hz", 100},      {"high_hz", 2700},
               {"on_air", false},  {"sending", nullptr}, {"borrowed", nullptr}};
    json own{{"hz", 14'200'000}, {"mode", "usb"}};  // where the person is
    json power{{"percent", 80}, {"plugged_in", false}, {"steady", true}};
    json over = json::object(), hold;
    std::string by;
    std::map<std::string, std::string> refuses;
    std::vector<std::pair<std::string, json>> calls;
    bool answers = true;
    int tuned = 0, n = 0, sent = 0;
    Loop::Id meter = 0, pictures = 0;
};

struct PretendSettings {
    explicit PretendSettings(Loop& loop) : bus(loop), me(bus, "Settings") {
        me.look("settings", [this](const json&, const Caller&) { return values; });
        me.look("memories", [this](const json&, const Caller&) { return memories; });
        me.look("kept", [this](const json& a, const Caller&) {
            if (wont_say) throw Refused("Not now.");
            return a.at("name") == "scanner" ? kept : json();
        });
        me.change("keep", [this](const json& a, const Caller&) -> json {
            CHECK_EQ(a.at("name"), "scanner");
            kept = a.at("value");
            return nullptr;
        });
        me.start();
    }
    void set(const std::string& name, const json& value) {
        values[name] = value;
        me.changed("settings", {{name, value}});
    }
    void save(const json& all) {
        memories = all;
        me.changed("memories", all);
    }

    Bus bus;
    Service me;
    json values{{"radio.volume", 30}}, memories = json::array(), kept;
    bool wont_say = false;
};

struct PretendStations {
    explicit PretendStations(Loop& loop) : bus(loop), me(bus, "Stations") {
        me.look("place", [](const json&, const Caller&) {
            return json{{"region", 1}, {"lat", 51.5}, {"lon", 0.1}, {"cc", "GB"}};
        });
        me.look("birdies", [this](const json&, const Caller&) {
            return json{{"searched", nullptr}, {"list", birdies}};
        });
        me.look("name", [](const json& a, const Caller&) {
            const bool tower = a.at("hz") == 118'500'000;
            return json{{"name", tower ? "Tower" : "Airband"}, {"kind", tower ? "utility" : "band"}};
        });
        me.look("aircraft", [](const json& a, const Caller&) {
            return json{{"area", a.value("area", "europe")},
                        {"families", {{{"freqs", {{{"hz", 5'598'000}}, {{"hz", 8'864'000}}}}}}}};
        });
        me.look("cb", [](const json& a, const Caller&) {
            json channels = json::array();
            for (int n = 1; n <= 40; ++n)
                channels.push_back({{"n", n},
                                    {"hz", 26'965'000 + (n - 1) * 10'000},
                                    {"mode", "fm"},
                                    {"modes", {"fm", "am", "usb", "lsb"}}});
            return json{{"plan", a.value("plan", "europe")}, {"name", "Europe"}, {"channels", channels}};
        });
        me.change("add_birdies", [this](const json& a, const Caller&) -> json {
            CHECK(a.at("instead").get<bool>());
            birdies = a.at("birdies");
            me.changed("birdies");
            return nullptr;
        });
        me.start();
    }

    Bus bus;
    Service me;
    json birdies = json::array();
};

struct PretendSound {
    explicit PretendSound(Loop& loop) : bus(loop), me(bus, "Sound") {
        me.listen("watch_record", [this](const json& a, const Caller&) -> json {
            if (!refuses.empty()) throw Refused(refuses);
            records.push_back(a);
            running = true;
            WavWriter file(paths::data("watch/") + a.at("watch").get<std::string>() + "/" +
                               a.at("file").get<std::string>(),
                           24'000, "");
            file.add(sound);
            return nullptr;
        });
        me.listen("watch_record_stop", [this](const json&, const Caller&) -> json {
            running = false;
            return nullptr;
        });
        me.listen("watch_keep", [this](const json& a, const Caller&) -> json {
            kept.push_back(a);
            return nullptr;
        });
        me.start();
    }

    Bus bus;
    Service me;
    std::string refuses;
    std::vector<json> records, kept;
    std::vector<int16_t> sound = std::vector<int16_t>(72'000, 100);
    bool running = false;
};

// Who presses. The name on D-Bus says who it is: Display, Web or Mcp.
struct Person {
    explicit Person(Loop& l, const std::string& name)
        : loop(l), bus(l), me(bus, name), scanner(bus, "Scanner") {
        me.start();
    }
    // Empty when it was done, else the sentence it was refused with.
    std::string ask(Door door, const std::string& action, const json& args = json::object()) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        if (door == Door::look) scanner.look(action, args, take);
        if (door == Door::listen) scanner.listen(action, args, take);
        if (door == Door::change) scanner.change(action, args, take);
        if (door == Door::send) scanner.send(action, args, take);
        if (!CHECK(wait_for(loop, 6000, [&] { return answer.has_value(); }))) return "no answer";
        value = answer->value;
        return answer->ok ? "" : answer->error;
    }
    std::string listen(const std::string& action, const json& args = json::object()) {
        return ask(Door::listen, action, args);
    }
    std::string change(const std::string& action, const json& args = json::object()) {
        return ask(Door::change, action, args);
    }
    json look(const std::string& what, const json& args = json::object()) {
        CHECK_EQ(ask(Door::look, what, args), "");
        return value;
    }

    Loop& loop;
    Bus bus;
    Service me;
    Client scanner;
    json value;
};
}  // namespace ox::scanner
