// The program itself, as the others meet it: over D-Bus, with a pretend Radio and Settings, and killed in the
// middle.
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>

#include "check.hpp"
#include "common/bus.hpp"
#include "common/paths.hpp"
#include "common/releases.hpp"

using namespace ox;
namespace fs = std::filesystem;

namespace {
class Program {
public:
    Program() {
        char name[] = "ox62-stations";
        char* arguments[] = {name, nullptr};
        if (posix_spawn(&pid_, OX62_STATIONS, nullptr, nullptr, arguments, environ)) CHECK(false);
    }
    ~Program() { end(SIGKILL); }
    int end(int signal) {
        if (!pid_) return 0;
        int status = 0;
        kill(pid_, signal);
        waitpid(pid_, &status, 0);
        pid_ = 0;
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

private:
    pid_t pid_ = 0;
};

// Runs the loop until it's true, or ten seconds have gone.
template <class Fn>
bool until(Loop& loop, Fn fn) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!fn()) {
        if (std::chrono::steady_clock::now() > end) return false;
        sd_event_run(loop.raw(), 20'000);
    }
    return true;
}

// The other services, as far as Stations asks them.
struct Others {
    explicit Others(Bus& bus) : settings(bus, "Settings"), radio(bus, "Radio") {
        settings.look("settings", [this](const json&, const Caller&) { return values; });
        settings.look("memories", [this](const json&, const Caller&) { return memories; });
        radio.look("state", [this](const json&, const Caller&) { return json{{"hz", hz}, {"mode", "usb"}}; });
        settings.start();
        radio.start();
    }
    void set(const std::string& name, const json& value) {
        values[name] = value;
        settings.changed("settings", {{name, value}});
    }
    void tune(int64_t to) {
        hz = to;
        radio.changed("state", {{"hz", hz}, {"mode", "usb"}});
    }
    void save(const json& all) {
        memories = all;
        settings.changed("memories");
    }

    json values{{"me.grid", ""}, {"me.country", "auto"}}, memories = json::array();
    int64_t hz = 14'250'000;
    Service settings, radio;
};

struct Test {
    Loop loop;
    Bus bus{loop};
    Others others{bus};
    Client stations{bus, "Stations"};
    // The one that may tell what others have reported.
    Bus theirs{loop};
    Service activity{theirs, "Activity"};
    Client from_activity{theirs, "Stations"};
    json last;  // the latest answer to ask()

    Test() { activity.start(); }

    // Not wait(): the pretend services run on this loop too.
    Answer ask(Door door, const std::string& what, const json& args = json::object()) {
        return ask(stations, door, what, args);
    }
    Answer ask(Client& from, Door door, const std::string& what, const json& args) {
        std::optional<Answer> got;
        const auto take = [&](const Answer& a) { got = a; };
        if (door == Door::look) from.look(what, args, take);
        if (door == Door::listen) from.listen(what, args, take);
        if (door == Door::change) from.change(what, args, take);
        if (door == Door::send) from.send(what, args, take);
        if (!CHECK(until(loop, [&] { return got.has_value(); }))) return {};
        return *got;
    }
    json look(const std::string& what, const json& args = json::object()) {
        const Answer a = ask(Door::look, what, args);
        if (!a.ok) std::fprintf(stderr, "%s: %s\n", what.c_str(), a.error.c_str());
        CHECK(a.ok);
        return a.value;
    }
    bool ready() {
        for (int i = 0; i < 1000; ++i) {
            if (ask(Door::look, "lists").ok) return true;
            std::this_thread::sleep_for(Millis(10));
        }
        return false;
    }
};

void put_lists() {
    fs::create_directories(paths::share(""));
    for (const char* name : {"stations.db", "towns.db"})
        fs::copy_file(fs::path(TEST_LISTS) / name, paths::share(name), fs::copy_options::overwrite_existing);
}

// A new radio, before anything is set, and without the lists.
void without_lists() {
    Test t;
    Program program;
    CHECK(t.ready());
    CHECK_EQ(t.look("lists")["from"], "none");
    CHECK(t.look("lists")["made_time"].is_null());
    CHECK_EQ(t.look("name", {{"hz", 14'250'000}})["name"], "20m");
    for (const char* what : {"local", "global", "special", "aircraft", "countries", "find"})
        CHECK(t.look(what).is_object());
    for (const char* what : {"volmet", "activity"}) CHECK_EQ(t.look(what), json::array());
    CHECK_EQ(t.look("birdies"), json({{"searched", nullptr}, {"list", json::array()}}));
    // CB goes by the part of the world, and needs no list.
    CHECK_EQ(t.look("cb")["plan"], "europe");
    CHECK_EQ(t.look("name", {{"hz", 27'185'000}})["name"], "CB 19");
    CHECK_EQ(t.look("find_town", {{"text", "london"}}), json::array());
    CHECK_EQ(t.look("country_of", {{"calls", {"N0CALL"}}}), json::array());
    CHECK_EQ(t.look("place")["region"], 1);
}

void the_name_under_the_frequency() {
    Test t;
    Program program;
    CHECK(t.ready());
    json here;
    t.stations.follow("here", [&](const json& v) { here = v; });
    const auto shows = [&](const std::string& name) {
        return until(t.loop, [&] { return here.is_object() && here["name"] == name; });
    };
    CHECK(shows("20m"));
    t.others.tune(14'074'000);
    CHECK(shows("FT8"));
    t.others.tune(93'500'000);
    CHECK(shows("FM"));
    // The grid square brings the local stations.
    json place;
    t.stations.follow("place", [&](const json& v) { place = v; });
    t.others.set("me.grid", "IO91WM");
    CHECK(shows("BBC Radio 4"));
    CHECK_EQ(here["kind"], "local");
    CHECK(until(t.loop, [&] { return place["grid"] == "IO91WM"; }));
    CHECK_EQ(place["zone"], "Europe/London");
    CHECK_EQ(t.look("local")["has_list"], true);
    // A memory with a name of one's own wins, until it is deleted.
    t.others.save({{{"id", 7}, {"name", "Kitchen"}, {"hz", 93'500'000}, {"mode", "wfm"}}});
    CHECK(shows("Kitchen"));
    t.others.save(json::array());
    CHECK(shows("BBC Radio 4"));
    // Elsewhere those stations are out of reach.
    t.others.set("me.grid", "JO62");
    CHECK(shows("FM"));
    // CB too goes by the country.
    t.others.tune(26'605'400);
    CHECK(shows("CB 45"));
    CHECK_EQ(t.look("cb")["plan"], "germany");
    CHECK_EQ(t.look("cb", {{"plan", "usa"}})["own"], false);
    t.others.set("me.country", "NZ");
    CHECK(until(t.loop, [&] { return place["cc"] == "NZ"; }));
    // Somebody reports a station.
    t.others.tune(14'288'000);
    CHECK(shows("20m"));
    const json report{{"call", "N0CALL/P"},
                      {"hz", 14'288'000},
                      {"mode", "usb"},
                      {"time", std::time(nullptr)},
                      {"kind", "hill"}};
    CHECK_EQ(t.ask(Door::listen, "spots", json::array({report})).error, "That isn't for this program.");
    CHECK(t.ask(t.from_activity, Door::listen, "spots", json::array({report})).ok);
    CHECK(shows("N0CALL/P"));
    CHECK_EQ(t.look("activity", {{"band", "20m"}}).size(), 1u);
    CHECK_EQ(program.end(SIGTERM), 0);
}

void birdies_are_kept() {
    Test t;
    const json none{{"searched", nullptr}, {"list", json::array()}};
    const auto add = [&t](const json& birdies, bool instead = false) {
        return t.ask(Door::change, "add_birdies", {{"birdies", birdies}, {"instead", instead}}).ok;
    };
    const json first{{"hz", 21'200'000}, {"dbm", -104}}, beside{{"hz", 21'200'100}, {"dbm", -99}},
        other{{"hz", 7'100'000}};
    const int64_t began = std::time(nullptr);
    {
        Program program;
        CHECK(t.ready());
        CHECK(add({first, other, beside}, true));
        CHECK(!t.ask(Door::change, "add_birdies", {{"birdies", "x"}}).ok);
        CHECK(!add({{{"hz", 5'000'000}}, {{"hz", "x"}}}));  // all of them or none
        CHECK(!add({{{"hz", 5'000'000}, {"dbm", "loud"}}}, true));
        CHECK_EQ(t.look("birdies")["list"].size(), 2u);
    }  // killed
    {
        Program program;
        CHECK(t.ready());
        const json birdies = t.look("birdies");
        CHECK_EQ(birdies["list"], json({{{"hz", 7'100'000}, {"band", "40m"}, {"dbm", nullptr}},
                                        {{"hz", 21'200'000}, {"band", "15m"}, {"dbm", -104.0}}}));
        CHECK(birdies["searched"] >= began);
        CHECK_EQ(t.look("name", {{"hz", 21'200'000}})["kind"], "birdie");
        // That was a station.
        CHECK(t.ask(Door::change, "remove_birdie", {{"hz", 21'200'000}}).ok);
        CHECK_EQ(t.ask(Door::change, "remove_birdie", {{"hz", 21'200'000}}).error,
                 "That one isn't in the list.");
        CHECK_EQ(t.look("name", {{"hz", 21'200'000}})["kind"], "band");
        CHECK_EQ(t.look("birdies")["list"].size(), 1u);
        // The next search takes the place of this one.
        CHECK(add(json::array({first}), true));
        CHECK_EQ(t.look("birdies")["list"].size(), 1u);
        CHECK_EQ(t.look("birdies")["list"][0]["hz"], 21'200'000);
        CHECK(t.ask(Door::change, "clear_birdies").ok);
        CHECK_EQ(t.look("birdies"), none);
    }
    // A file that a power cut left half written is no reason not to start, and neither is a strange one.
    std::ofstream(paths::data("stations/stations.db")) << "SQLite format 3";
    for (const char* text :
         {"[7100000, 212", "[7100000]", R"({"birdies": 5})", R"({"birdies": [{"hz": "x"}]})"}) {
        std::ofstream(paths::data("stations/birdies.json")) << text;
        Program program;
        CHECK(t.ready());
        CHECK_EQ(t.look("birdies"), none);
        CHECK_EQ(t.look("lists")["from"], "system");
    }
}

// A part of the card that can't be read any more. Only the towns are gone.
void damaged_towns() {
    const std::string towns = paths::share("towns.db");
    const auto size = fs::file_size(towns);
    CHECK(size > 8192);
    std::fstream(towns, std::ios::in | std::ios::out | std::ios::binary).seekp(4096)
        << std::string(size - 4096, 'x');
    {
        Test t;
        Program program;
        CHECK(t.ready());
        t.others.tune(14'074'000);
        t.others.set("me.grid", "IO91WM");
        json here, place;
        t.stations.follow("here", [&](const json& v) { here = v; });
        t.stations.follow("place", [&](const json& v) { place = v; });
        CHECK(until(t.loop, [&] { return here.is_object() && here["name"] == "FT8"; }));
        CHECK(until(t.loop, [&] { return place.is_object() && place["grid"] == "IO91WM"; }));
        CHECK_EQ(t.look("find_town", {{"text", "london"}}), json::array());
        CHECK_EQ(program.end(SIGTERM), 0);
    }
    put_lists();
}

void strange_questions() {
    Test t;
    Program program;
    CHECK(t.ready());
    const std::vector<json> strange{nullptr,
                                    5,
                                    "x",
                                    json::array(),
                                    {{"hz", "x"}},
                                    {{"hz", {1, "x"}}},
                                    {{"hz", -1}},
                                    {{"hz", 9e300}},
                                    {{"from", "x"}},
                                    {{"from", -1}, {"to", 9'000'000'000'000'000'000}, {"max", 1'000'000'000}},
                                    {{"max", "x"}},
                                    {{"max", -1}, {"skip", -1}, {"from", -1}},
                                    {{"kinds", 5}},
                                    {{"part", 5}},
                                    {{"area", {}}},
                                    {{"text", std::string(100'000, 'a')}},
                                    {{"text", "' OR 1 --"}},
                                    {{"text", 5}},
                                    {{"calls", {5}}},
                                    {{"calls", "N0CALL"}},
                                    {{"calls", std::vector<std::string>(5000, std::string(300, '/'))}},
                                    {{"on", "yesterday"}},
                                    {{"on", 9'000'000'000'000}},
                                    {{"id", 5}},
                                    {{"id", "memory:x"}},
                                    {{"view", "x"}},
                                    {{"kind", 1}},
                                    {{"order", "x"}},
                                    {{"country", std::string(5000, 'x')}},
                                    {{"language", {1}}},
                                    {{"search", "%"}},
                                    {{"plan", 5}},
                                    {{"plan", "mars"}},
                                    {{"birdies", {1, 2}}},
                                    {{"birdies", {{{"hz", 9e300}}}}}};
    // Any answer or refusal will do, but it has to be there still.
    for (const char* what : {"here",       "name",     "names",  "find",  "station",  "global", "countries",
                             "special",    "aircraft", "volmet", "local", "activity", "place",  "find_town",
                             "country_of", "birdies",  "lists",  "cb",    "cb_plans", "nothing"})
        for (const json& args : strange) t.ask(Door::look, what, args);
    for (const json& args : strange) {
        t.ask(t.from_activity, Door::listen, "spots", args);
        t.ask(Door::change, "add_birdies", args);
        t.ask(Door::change, "remove_birdie", args);
    }
    CHECK_EQ(t.look("name", {{"hz", 14'074'000}})["name"], "FT8");
    // A hundred names at the most, however many are asked for.
    CHECK_EQ(t.look("names", {{"from", 0}, {"to", 1'000'000'000}, {"max", 5000}}).size(), 100u);
    CHECK_EQ(t.look("name", {{"hz", std::vector<int64_t>(5000, 14'074'000)}}).size(), 200u);
    // Nothing here can lead to sending.
    for (const char* what : {"spots", "add_birdies", "update_lists", "tune", "send"})
        CHECK(!t.ask(Door::send, what).ok);
    // An update that isn't allowed to have an address says so at once.
    if (release_file("stations", "stations.db").empty())
        CHECK_EQ(t.ask(Door::change, "update_lists").error, "This OX62 doesn't know where its updates are.");
}
}  // namespace

int main() {
    without_lists();
    put_lists();
    the_name_under_the_frequency();
    birdies_are_kept();
    damaged_towns();
    strange_questions();
    return checks_failed();
}
