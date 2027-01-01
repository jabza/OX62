// Flights as the screen and the web page meet it, with a pretend adsb.lol.
#include <fstream>

#include "online/tests/world.hpp"
#include "samples.hpp"

using namespace ox::online;
using namespace ox::online::flights;

namespace {
struct Here : World {
    explicit Here(double speed = 60, bool at_home = true, double began = new_years_eve)
        : World(speed, json::object(), began) {
        if (at_home) stations.home("IO91WM", "GB", 51.4779, -0.0015);
        site.answer("/adsb_lol/v2/point", [this](const Asked&) { return answer; });
    }
    void go() {
        screen.reset();
        begin(flights_part);
        screen = std::make_unique<Person>(loop, "Flights", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    json now() { return screen->look("aircraft"); }
    bool says(const std::string& state) {
        return until([&] { return now()["state"] == state; });
    }
    int asked() const { return site.count("/adsb_lol"); }
    Answered answer{200, sky({plane("4ca2b1", 51.5, 0.2), plane("4ca2b2", 51.6, 0)})};
    std::unique_ptr<Person> screen;
};

void looked_at() {
    Here h;
    h.go();
    h.until([] { return false; }, 1500);
    CHECK_EQ(h.asked(), 0);  // nobody looks
    CHECK_EQ(h.now()["state"], "asking");
    CHECK_EQ(h.now()["range_km"], 100);
    CHECK_EQ(h.screen->listen("open"), "");
    CHECK(h.says("ok"));
    const json all = h.now();
    CHECK_EQ(all["list"].size(), 2u);
    CHECK_EQ(all["list"][0]["id"], "4CA2B2");
    CHECK_EQ(all["credit"], "adsb.lol (ODbL)");
    CHECK(all["updated"] > new_years_eve);
    CHECK_EQ(all["again"].get<double>() - all["updated"].get<double>() > 50, true);
    const Asked first = h.site.asked("/adsb_lol")[0];
    CHECK_EQ(first.path, "/adsb_lol/v2/point/51.5/0.0/59");
    for (const char* personal : {"IO91", "51.47", "0.0015", "N0CALL"})
        CHECK(first.whole.find(personal) == std::string::npos);
    // Every minute, and not once more when the page opens it too.
    CHECK_EQ(Person(h.loop, "Flights", "Web").listen("open"), "");
    CHECK(h.until([&] { return h.asked() == 3; }));
    const double took = h.time.now() - all["updated"].get<double>();
    CHECK(took > 100 && took < 200);

    // The same place, moved a little: new distances without another question.
    h.stations.home("IO91WM", "GB", 51.58, 0);
    CHECK(h.until([&] { return h.now()["list"][0]["km"] < 3; }));

    CHECK_EQ(h.screen->listen("close"), "");
    const int before = h.asked();
    h.until([] { return false; }, 2500);
    CHECK(h.asked() <= before + 1);
}

// A screen that crashed doesn't look any more.
void gone_screen() {
    Here h;
    h.go();
    h.screen->listen("open");
    CHECK(h.says("ok"));
    h.screen.reset();
    const int before = h.asked();
    h.until([] { return false; }, 3000);
    CHECK_EQ(h.asked(), before);
}

void wider() {
    Here h(20);
    h.go();
    h.screen->listen("open");
    CHECK(h.says("ok"));
    // A smaller circle is in the answer already. A wider one is asked for, but not within ten seconds.
    const double first = h.time.now();
    CHECK_EQ(h.screen->listen("range", {{"km", 14}}), "");
    CHECK_EQ(h.now()["list"].size(), 1u);
    CHECK_EQ(h.screen->listen("range", {{"km", 200}}), "");
    CHECK(h.until([&] { return h.asked() == 2; }));
    CHECK(h.time.now() - first > 7 && h.time.now() - first < 30);
    CHECK(h.site.asked("/adsb_lol")[1].path.ends_with("/113"));
    for (const json& odd : {json(5), json(1000), json("x"), json()})
        CHECK(!h.screen->listen("range", {{"km", odd}}).empty());
    CHECK_EQ(h.now()["range_km"], 200);
    h.end();
    h.go();
    CHECK_EQ(h.now()["range_km"], 200);  // for good
    Person mcp(h.loop, "Flights", "Mcp");
    CHECK_EQ(mcp.listen("range", {{"km", 50}}), "MCP can't do this. It's for the person who uses the radio.");
    CHECK_EQ(h.now()["range_km"], 200);
}

void failing() {
    Here h(300, false);
    h.go();
    h.screen->listen("open");
    CHECK(h.says("no_place"));
    CHECK_EQ(h.asked(), 0);
    h.network = false;
    h.stations.home("IO91WM");
    CHECK(h.says("no_internet"));
    CHECK_EQ(h.asked(), 0);
    h.network = true;
    CHECK(h.says("ok"));
    // It doesn't answer any more. They stay for five minutes, and then they're far away.
    h.answer = {500, "Down"};
    CHECK(h.says("no_answer"));
    CHECK_EQ(h.now()["list"].size(), 2u);
    CHECK(h.until([&] { return h.now()["list"].empty(); }));
    CHECK(h.time.now() - h.now()["updated"].get<double>() >= 300);
    h.answer = {200, "<html>"};
    const int before = h.asked();
    CHECK(h.until([&] { return h.asked() > before; }));
    CHECK(h.says("no_answer"));
    h.answer = {200, sky(json::array({plane("4ca2b1", 51.5, 0.2)}))};
    CHECK(h.says("ok"));
    CHECK_EQ(h.now()["list"].size(), 1u);
}

void too_much() {
    Here h(600);
    h.go();
    h.answer = {429, "", "Retry-After: 1200\r\n"};
    h.screen->listen("open");
    CHECK(h.says("busy"));
    const double since = h.time.now();
    CHECK(std::abs(h.now()["again"].get<double>() - since - 1200) < 120);
    // Also over a restart: the site hasn't forgotten.
    h.end();
    h.go();
    h.answer = {200, sky(json::array())};
    h.screen->listen("open");
    CHECK_EQ(h.now()["state"], "busy");
    CHECK(h.until([&] { return h.asked() == 2; }));
    CHECK(h.time.now() - since > 1000);
    CHECK(h.says("ok"));
    // Without a word on how long: a quarter of an hour.
    h.answer = {429, ""};
    CHECK(h.says("busy"));
    CHECK(h.now()["again"].get<double>() - h.time.now() > 600);
}

void refused() {
    Here h(1800);
    h.go();
    h.answer = {403, "No"};
    h.screen->listen("open");
    CHECK(h.says("refused"));
    const double again = h.now()["again"].get<double>() - h.time.now();
    CHECK(again > 3000 && again <= 3700);
    CHECK(h.until([&] { return h.asked() == 2; }));
    CHECK(h.until([&] { return h.now()["again"].get<double>() - h.time.now() > 5000; }));  // two hours now
}

// Its 480th answer of the day, and the first of the next.
void enough_for_a_day() {
    const double midnight = 1798761600;
    Here h(600, true, midnight - 1800);
    fs::create_directories(h.folder.path + "/card");
    Store(h.folder.path + "/card")
        .write("flights",
               {midnight - 1900, {{"range_km", 50}, {"allowance", {{"day", 20818}, {"count", 479}}}}});
    h.go();
    h.screen->listen("open");
    CHECK(h.says("used_up"));
    CHECK_EQ(h.asked(), 1);
    CHECK_EQ(h.now()["list"].size(), 2u);
    CHECK_EQ(h.now()["again"], midnight);
    CHECK(h.until([&] { return h.asked() == 2; }));
    CHECK(h.time.now() >= midnight);
    CHECK(h.says("ok"));
}
}  // namespace

int main() {
    looked_at();
    gone_screen();
    wider();
    failing();
    too_much();
    refused();
    enough_for_a_day();
    return checks_failed();
}
