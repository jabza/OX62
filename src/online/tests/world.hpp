#pragma once
// Online with everything around it pretended: the sites, the clock, and the services it asks. They are all on
// the test's own loop.
#include <chrono>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../online.hpp"
#include "check.hpp"
#include "site.hpp"
#include "until.hpp"

namespace ox::online {
namespace fs = std::filesystem;

constexpr double new_years_eve = 1798747200;  // 2026-12-31, 20:00 UTC

// Time that goes faster than ours, from a moment the test chooses.
struct FastTime {
    explicit FastTime(double began, double speed) : began(began), speed(speed) {}
    Clock clock() {
        return Clock([this] { return now(); }, speed);
    }
    double now() const {
        const std::chrono::duration<double> gone = std::chrono::steady_clock::now() - start;
        return began + gone.count() * speed;
    }
    double began, speed;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

struct Folder {
    Folder() {
        std::string name = (fs::temp_directory_path() / "online.XXXXXX").string();
        if (!mkdtemp(name.data())) CHECK(false);
        path = name;
    }
    ~Folder() { fs::remove_all(path); }
    std::string path;
};

struct PretendRadio {
    explicit PretendRadio(Loop& loop) : bus(loop), me(bus, "Radio") {
        me.look("state", [this](const json&, const Caller&) { return state; });
        me.look("meter", [](const json&, const Caller&) { return json::object(); });
        for (const char* action : {"borrow", "give_back", "tune", "filter", "receive"})
            me.listen(action, [this, action = std::string(action)](const json& a, const Caller& c) -> json {
                calls.push_back({action, a});
                if (const auto no = refuses.find(action); no != refuses.end()) throw Refused(no->second);
                const bool theirs = !state["borrowed"].is_null();
                if (action == "borrow") {
                    person = {{"hz", state["hz"]}, {"mode", state["mode"]}};
                    state["borrowed"] = {{"by", "online"}, {"why", a.at("why")}};
                    gone = me.when_gone(c, [this] { ended(); });
                } else if (action == "give_back") {
                    ended();
                } else if (action == "tune") {
                    CHECK(theirs);  // or it would be the person's own dial
                    state.update(a);
                }
                tell();
                return nullptr;
            });
        me.start();
    }
    void ended() {
        if (state["borrowed"].is_null()) return;
        state["borrowed"] = nullptr;
        state.update(person);
        tell();
    }
    void touched() { ended(); }
    void set(const json& changes) {
        state.update(changes);
        tell();
    }
    void tell() { me.changed("state", state); }
    void meter(double dbm) { me.changed("meter", {{"hz", state["hz"]}, {"dbm", dbm}, {"peak_dbm", dbm}}); }

    int count(const std::string& action) const {
        int n = 0;
        for (const auto& [name, args] : calls) n += name == action;
        return n;
    }
    std::vector<int64_t> tuned() const {
        std::vector<int64_t> all;
        for (const auto& [name, args] : calls)
            if (name == "tune") all.push_back(args.at("hz"));
        return all;
    }
    json last(const std::string& action) const {
        for (auto c = calls.rbegin(); c != calls.rend(); ++c)
            if (c->first == action) return c->second;
        return nullptr;
    }

    Bus bus;
    Service me;
    json state{{"hz", 14'200'000}, {"mode", "usb"}, {"sending", nullptr}, {"borrowed", nullptr}};
    json person;  // where it goes back to
    std::map<std::string, std::string> refuses;
    std::vector<std::pair<std::string, json>> calls;
    Bus::Watch gone;
};

struct PretendSettings {
    explicit PretendSettings(Loop& loop, const json& more) : bus(loop), me(bus, "Settings") {
        values.update(more);
        me.look("settings", [this](const json&, const Caller&) { return values; });
        me.look("kept", [this](const json& a, const Caller&) { return kept.value(a.at("name"), json()); });
        me.change("keep", [this](const json& a, const Caller&) -> json {
            kept[a.at("name").get<std::string>()] = a.at("value");
            return nullptr;
        });
        me.look("secrets", [this](const json&, const Caller&) { return which_secrets(); });
        me.change("secret",
                  [this](const json& a, const Caller&) { return secrets.value(a.at("name"), json()); });
        me.change("set_secret", [this](const json& a, const Caller&) -> json {
            const std::string value = a.at("value");
            for (const char c : value)
                if (static_cast<unsigned char>(c) < ' ')
                    throw Refused("That isn't text.");  // as the real one
            secret(a.at("name"), value);
            return nullptr;
        });
        me.start();
    }
    void set(const json& changes) {
        values.update(changes);
        me.changed("settings", changes);
    }
    void secret(const std::string& name, const std::string& value) {
        secrets[name] = value;
        me.changed("secrets", which_secrets());
    }
    json which_secrets() const {
        json all = json::object();
        for (const auto& [name, value] : secrets.items()) all[name] = value != "";
        return all;
    }
    Bus bus;
    Service me;
    json values{{"me.call", ""},
                {"me.ending", ""},
                {"me.grid", ""},
                {"transmit.watts", 5.0},
                {"display.mark_activity", false},
                {"report.on", false}};
    json kept = json::object(), secrets = json::object();
};

struct PretendStations {
    explicit PretendStations(Loop& loop) : bus(loop), me(bus, "Stations") {
        me.look("place", [this](const json&, const Caller&) { return place; });
        me.look("country_of", [this](const json& a, const Caller&) {
            json all = json::array();
            for (const std::string call : a.at("calls")) {
                ++looked_up[call];
                const auto c = countries.find(call.substr(0, 2));
                json row = c == countries.end() ? json{{"name", ""}} : c->second;
                row["call"] = call;
                all.push_back(row);
            }
            return all;
        });
        for (const char* what : {"find", "special", "volmet", "aircraft", "local", "activity"})
            me.look(what, [this, what = std::string(what)](const json& a, const Caller&) -> json {
                asked.push_back({what, a});
                const auto it = lists.find(what);
                return it == lists.end() ? json::array() : it->second(a);
            });
        me.listen("spots", [this](const json& a, const Caller&) -> json {
            for (const json& s : a) spots.push_back(s);
            return nullptr;
        });
        me.start();
    }
    void home(const std::string& grid, const std::string& cc = "GB", double lat = 51.5, double lon = -0.1) {
        place = {{"grid", grid}, {"lat", lat}, {"lon", lon}, {"cc", cc}, {"country", "United Kingdom"}};
        me.changed("place", place);
    }
    Bus bus;
    Service me;
    json place = {{"grid", ""}, {"lat", 51.5}, {"lon", -0.1}, {"cc", ""}, {"country", ""}};
    // By the first two letters of a callsign.
    std::map<std::string, json> countries{
        {"1Q", {{"name", "Germany"}, {"iso", "DE"}, {"continent", "EU"}, {"lat", 51}, {"lon", 10}}},
        {"2Q", {{"name", "Japan"}, {"iso", "JP"}, {"continent", "AS"}, {"lat", 36}, {"lon", 138}}}};
    std::map<std::string, int> looked_up;
    std::map<std::string, std::function<json(const json&)>> lists;
    std::vector<std::pair<std::string, json>> asked;
    std::vector<json> spots;
};

struct PretendLogbook {
    explicit PretendLogbook(Loop& loop) : bus(loop), me(bus, "Logbook") {
        me.look("heard", [this](const json& a, const Caller&) {
            ++reads;
            json found = json::array();
            for (const json& r : rows) {
                const bool right = !a.contains("source") || r.at("source") == a["source"];
                if (right && r.at("last").get<double>() >= a.value("since", 0.0)) found.push_back(r);
            }
            const size_t from = std::min<size_t>(a.value("offset", 0u), found.size());
            const size_t to = std::min<size_t>(from + std::min(a.value("limit", 100u), 1000u), found.size());
            json page = json::array();
            for (size_t i = from; i < to; ++i) page.push_back(found[i]);
            return json{{"total", found.size()}, {"offset", from}, {"heard", page}};
        });
        me.start();
    }
    // What Digital would have read.
    json& hear(const std::string& call, const std::string& band, int64_t hz, double time,
               const std::string& mode = "FT8") {
        rows.push_back({{"id", ++id},
                        {"source", "digital"},
                        {"call", call},
                        {"band", band},
                        {"hz", hz},
                        {"mode", mode},
                        {"strength", "-14 dB"},
                        {"grid", ""},
                        {"name", ""},
                        {"note", ""},
                        {"first", time},
                        {"last", time},
                        {"km", nullptr},
                        {"lat", nullptr},
                        {"lon", nullptr}});
        return rows.back();
    }
    void tell() { me.changed("heard"); }
    Bus bus;
    Service me;
    json rows = json::array();
    int id = 0, reads = 0;
};

// Who presses. Without a name it's a person at this computer, whom the services take for anybody.
struct Person {
    Person(Loop& loop, const std::string& asks, const std::string& name = "")
        : loop(loop), bus(loop), them(bus, asks) {
        them.on_presence([this](bool there) { them_there = there; });
        if (name.empty()) return;
        me = std::make_unique<Service>(bus, name);
        me->start();
    }
    Answer ask(Door door, const std::string& what, const json& args) {
        std::optional<Answer> answer;
        const auto take = [&](const Answer& a) { answer = a; };
        if (door == Door::look) them.look(what, args, take);
        if (door == Door::listen) them.listen(what, args, take);
        if (door == Door::change) them.change(what, args, take);
        if (!CHECK(wait_for(loop, 10'000, [&] { return answer.has_value(); }))) return {};
        return *answer;
    }
    json look(const std::string& what, const json& args = json::object()) {
        const Answer a = ask(Door::look, what, args);
        CHECK_EQ(a.error, "");
        return a.value;
    }
    // Empty when it was done, else the sentence it was refused with.
    std::string listen(const std::string& action, const json& args = json::object()) {
        return ask(Door::listen, action, args).error;
    }
    std::string change(const std::string& action, const json& args = json::object()) {
        return ask(Door::change, action, args).error;
    }
    Loop& loop;
    Bus bus;
    Client them;
    std::unique_ptr<Service> me;
    bool them_there = false;
};

struct World {
    explicit World(double speed, const json& settings_too = json::object(), double began = new_years_eve)
        : time(began, speed), settings(loop, settings_too), stations(loop) {}

    Around around() {
        Around a;
        a.clock = time.clock();
        a.fetch.pretend_port = site.port();
        a.fetch.sites = Pretend{site.port()}.sites();
        a.fetch.has_network = [this] { return network; };
        a.card = folder.path + "/card";
        a.memory = folder.path + "/memory";
        a.voacap = voacap;
        return a;
    }
    // part: which one is tried, like activity_part.
    void begin(std::unique_ptr<Part> (*part)(Online&)) {
        bus = std::make_unique<Bus>(loop);
        online = std::make_unique<Online>(*bus, around());
        online->add(part(*online));
    }
    void end() {
        online.reset();
        bus.reset();
    }
    template <class Fn>
    bool until(Fn fn, int ms = 10'000) {
        return wait_for(loop, ms, fn);
    }

    Loop loop;
    Folder folder;
    FastTime time;
    PretendSite site;
    bool network = true;
    Voacap voacap;
    PretendSettings settings;
    PretendStations stations;
    std::unique_ptr<Bus> bus;
    std::unique_ptr<Online> online;
};
}  // namespace ox::online
