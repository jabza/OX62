// Explore as a screen meets it: a list that is put together, turned over, and doesn't change under your hand.
#include <fstream>

#include "online/tests/world.hpp"

using namespace ox::online;

namespace {
json station(const std::string& name, int64_t hz, const std::string& iso = "RO") {
    return {{"id", "sw:" + name},
            {"name", name},
            {"iso", iso},
            {"country", "Romania"},
            {"text", ""},
            {"freqs",
             {{{"hz", hz},
               {"mode", "am"},
               {"on", true},
               {"lang", "English"},
               {"target", ""},
               {"start", 0},
               {"stop", 1440}}}}};
}

struct Here : World {
    explicit Here(double speed = 60, double began = new_years_eve)
        : World(speed, json::object(), began), logbook(loop) {
        stations.home("IO91WM", "RO");
        stations.lists["find"] = [this](const json& a) {
            if (a["kinds"] == json{"broadcast"}) only_for_here = a["for_here"];
            json rows = json::array();
            if (a["kinds"] == json{"broadcast"} && a["language"] == "English")
                for (int i = 0; i < 20; ++i)
                    rows.push_back(station("Radio " + std::to_string(i), 7'200'000 + i * 5000));
            if (a["kinds"] == json{"broadcast"} && a["language"] == "Romanian")
                rows = {station("Radio 3", 7'215'000), station("Radio Ours", 9'500'000)};
            return json{{"total", rows.size()}, {"rows", rows}};
        };
        stations.lists["local"] = [](const json&) {
            return json{
                {"stations",
                 {{{"hz", 93'500'000}, {"name", "Near"}, {"mode", "wfm"}, {"bars", 4}, {"on", true}}}}};
        };
        stations.lists["activity"] = [](const json&) {
            return json{{{"call", "1Q0ABC"},
                         {"hz", 14'285'000},
                         {"mode", "usb"},
                         {"kind", "park"},
                         {"place", "A Park"}}};
        };
    }
    void go() {
        begin(explore_part);
        screen = std::make_unique<Person>(loop, "Explore", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    json list(const json& which = json::object()) {
        json l = screen->look("explore", which);
        if (l["state"] == "getting")
            until([&] { return (l = screen->look("explore", which))["state"] != "getting"; });
        return l;
    }
    PretendLogbook logbook;
    std::unique_ptr<Person> screen;
    bool only_for_here = false;  // was asked for
};

std::vector<std::string> names(const json& list) {
    std::vector<std::string> all;
    for (const json& i : list["ideas"]) all.push_back(i["id"]);
    return all;
}

void a_list() {
    Here h;
    h.go();
    CHECK_EQ(h.screen->look("explore")["state"], "getting");
    const json l = h.list();
    CHECK_EQ(l["state"], "ok");
    CHECK_EQ(l["place_known"], true);
    CHECK_EQ(l["ideas"].size(), 12u);
    CHECK_EQ(l["more"], true);
    CHECK(h.only_for_here);  // as nobody can say what else gets here
    for (const json& i : l["ideas"])
        CHECK_EQ(i.contains("bars") && i["hz"].get<int64_t>() > 0 && !i["name"].get<std::string>().empty(),
                 true);
    // It asked for English, and for the language spoken here. Both had Radio 3, which is there once.
    std::map<std::string, int> seen;
    for (int skip = 0; skip < 200; skip += 12)
        for (const std::string& id : names(h.list({{"skip", skip}}))) ++seen[id];
    for (const auto& [id, n] : seen) CHECK_EQ(n, 1);
    CHECK(seen.contains("sw:Radio 3") && seen.contains("sw:Radio Ours") && seen.contains("local:93500000") &&
          seen.contains("report:1Q0ABC"));
    CHECK_EQ(h.list({{"skip", 500}})["ideas"].size(), 0u);
    CHECK_EQ(h.list({{"skip", 500}})["more"], false);
    const json ham = h.list({{"show", "ham"}});
    for (const json& i : ham["ideas"])
        CHECK(i["kind"] == "voice" || i["kind"] == "morse" || i["kind"] == "digital");
    CHECK(h.list({{"show", "mysteries"}})["ideas"].empty());
    CHECK(h.screen->ask(ox::Door::look, "explore", {{"show", "x"}}).refused);
    CHECK_EQ(h.site.count("/"), 0);  // nothing is fetched for this
}

void where_you_have_been() {
    Here h;
    h.go();
    const json first = h.list();
    const std::string id = first["ideas"][0]["id"];
    CHECK_EQ(h.screen->listen("explored", {{"id", id}}), "");
    CHECK(h.screen->listen("explored", {{"id", "nonsense"}}) != "");
    Person mcp(h.loop, "Explore", "Mcp");
    CHECK(h.until([&] { return mcp.them_there; }));
    // It went nowhere for the person.
    CHECK(mcp.listen("explored", {{"id", first["ideas"][1]["id"]}}) != "");
    CHECK(names(h.list()) == names(first));  // not under your hand
    CHECK(h.until([&] { return h.settings.kept.contains("online.explored"); }));
    CHECK(h.settings.kept["online.explored"].contains(id));

    // Later, with a new list, it's further down. The service was started again in between.
    h.screen.reset();
    h.end();
    h.go();
    h.until([&] { return h.time.now() > first["time"].get<double>() + 70; });
    const json later = h.list();
    CHECK(later["time"] > first["time"]);
    CHECK(names(later)[0] != id);

    // And after a week it's new again.
    h.settings.kept["online.explored"][id] = new_years_eve - 8 * 86400;
    h.screen.reset();
    h.end();
    h.go();
    CHECK_EQ(names(h.list())[0], id);
}

// Stations, Logbook and Bands may all be away. What is left is the bands' usual places.
void alone() {
    Here h;
    h.stations.lists.clear();
    h.stations.lists["find"] = [](const json&) -> json { throw ox::Refused("Not now."); };
    h.go();
    const json l = h.list();
    CHECK_EQ(l["state"], "ok");
    CHECK(l["ideas"].size() >= 4);
}

void no_town() {
    Here h;
    h.stations.home("");
    h.go();
    const json l = h.list();
    CHECK_EQ(l["place_known"], false);
    for (const json& i : l["ideas"])
        if (i["kind"] != "local") CHECK_EQ(i["bars"], 0);
    h.stations.home("IO91WM");
    CHECK(h.until([&] { return h.list()["place_known"] == true; }));
}

void no_clock() {
    Here h(1, 5000);
    h.go();
    CHECK_EQ(h.list()["state"], "clock");
}

// With a forecast: everything on 31m is heard, and nothing on 41m.
void only_what_is_heard() {
    Here h;
    h.voacap = {h.folder.path + "/voacapl", h.folder.path + "/tables", h.folder.path + "/work"};
    fs::create_directories(h.voacap.tables + "/coeffs");
    std::ofstream(h.voacap.tables + "/coeffs/coeff01w.bin") << "x";
    std::ofstream(h.voacap.program) << R"(#!/bin/sh
cp "$2/run/deck.dat" "$2/deck"
grep '^FREQUENCY' "$2/run/deck.dat" | while read -r line; do
  printf '%66s FREQ\n           ' ''
  echo "$line" | cut -c11- | fold -w5 | while read -r mhz; do
    case $mhz in 9.50) printf '   60' ;; *) printf '  -60' ;; esac
  done
  printf ' SNR\n'
done > "$2/run/deck.out")";
    fs::permissions(h.voacap.program, fs::perms::owner_all);
    h.go();
    const json l = h.list({{"show", "stations"}});
    CHECK(names(l) == (std::vector<std::string>{"sw:Radio Ours", "local:93500000"}));
    for (const json& i : l["ideas"]) CHECK_EQ(i["bars"], 4);
    CHECK(!h.only_for_here);
    std::ifstream deck(h.voacap.work + "/deck");
    const std::string asked{std::istreambuf_iterator<char>(deck), {}};
    CHECK(asked.find("TIME         21   21    1    1") != std::string::npos);  // the hour that it is
}
}  // namespace

int main() {
    a_list();
    where_you_have_been();
    alone();
    no_town();
    no_clock();
    only_what_is_heard();
    return checks_failed();
}
