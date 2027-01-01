// Activity as the others meet it, with pretend sites.
#include "online/tests/world.hpp"
#include "samples.hpp"

using namespace ox::online;
using namespace ox::online::activity;

namespace {
const json all_places{{"show", "places"}}, everyone{{"show", "everyone"}}, nearby{{"show", "nearby"}};

struct Here : World {
    explicit Here(const json& settings_too = json::object(), double speed = 120)
        : World(speed, settings_too) {
        stations.home("IO91WM");
        // One that was reported here, and one in Japan. Asked for reports from Europe, the site leaves that
        // out.
        site.answer("/hamqth/api/v2/spots", [this](const Asked& a) {
            const double t = time.now() - 30;
            json spots = json::array({spot("1Q0ABC", 14020, t)});
            if (a.path.find("fromCont") == std::string::npos)
                spots.push_back(spot("2Q0ABC", 7150, t - 60, "SSB", "", "2Q5XYZ"));
            return Answered{200, hamqth(spots)};
        });
        site.answer("/hamqth/api/v2/rbn", [](const Asked&) {
            return Answered{200, json{{"spots", {skimmed("1Q9ABC", 14010, 20)}}}.dump()};
        });
        site.answer("/spothole/api/v3/spots", [this](const Asked&) {
            return Answered{
                200,
                json::array({place("1Q3ABC", 14285000, time.now() - 40, "POTA", "DE-0123", "A Park", 50, 9)})
                    .dump()};
        });
    }
    std::vector<std::string> calls(const json& which) {
        std::vector<std::string> all;
        const json found = screen->look("reports", which);
        for (const json& r : found["reports"]) all.push_back(r["call"]);
        return all;
    }
    void go() {
        begin(activity_part);
        screen = std::make_unique<Person>(loop, "Activity", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    std::unique_ptr<Person> screen;
};
using Calls = std::vector<std::string>;

// Nothing is fetched for nobody.
void quiet() {
    Here h;
    h.go();
    h.until([] { return false; }, 1500);  // three minutes
    CHECK_EQ(h.site.count("/hamqth") + h.site.count("/spothole"), 0);
    CHECK_EQ(h.screen->look("state")["state"], "getting");
}

void looked_at() {
    Here h;
    h.go();
    CHECK_EQ(h.screen->listen("open", nearby), "");
    CHECK(h.until([&] { return h.calls(nearby) == Calls{"1Q0ABC"}; }));
    const Asked asked = h.site.asked("/hamqth/api/v2/spots")[0];
    CHECK(asked.path.ends_with("?limit=200&fromCont=EU"));
    CHECK(asked.whole.find("IO91") == std::string::npos);
    CHECK_EQ(h.site.count("/spothole"), 0);
    json r = h.screen->look("reports", nearby);
    CHECK_EQ(r["total"], 1);
    CHECK(h.until([&] { return h.screen->look("reports", nearby)["reports"][0]["flag"] == "DE"; }));
    r = h.screen->look("reports", nearby)["reports"][0];
    CHECK_EQ(r["country"], "Germany");
    CHECK_EQ(r["band"], "20m");
    CHECK(r["km"].get<double>() > 600 && r["km"].get<double>() < 800);
    json s = h.screen->look("state");
    CHECK_EQ(s["state"], "ok");
    CHECK_EQ(s["continent"], "EU");
    CHECK_EQ(s["continent_name"], "Europe");

    // Stations puts the names on the screen.
    CHECK(h.until([&] { return h.stations.spots.size() == 1; }));
    CHECK_EQ(h.stations.spots[0]["call"], "1Q0ABC");
    CHECK_EQ(h.stations.spots[0]["mode"], "cw");

    CHECK_EQ(h.screen->listen("open", everyone), "");
    CHECK(h.until([&] { return h.calls(everyone) == (Calls{"1Q0ABC", "2Q0ABC"}); }));
    CHECK(h.calls(nearby) == Calls{"1Q0ABC"});
    CHECK_EQ(h.screen->listen("open", all_places), "");
    CHECK(h.until([&] { return h.calls(all_places) == Calls{"1Q3ABC"}; }));

    const auto with = [&](json more) {
        more.update(everyone);
        return h.calls(more);
    };
    CHECK(with({{"mode", "voice"}}) == (Calls{"1Q3ABC", "2Q0ABC"}));
    CHECK(with({{"mode", "morse"}}) == (Calls{"1Q0ABC"}));
    CHECK(with({{"mode", "digital"}}).empty());
    CHECK(with({{"band", "40m"}}) == (Calls{"2Q0ABC"}));
    CHECK(with({{"order", "frequency"}}) == (Calls{"2Q0ABC", "1Q0ABC", "1Q3ABC"}));
    CHECK(with({{"order", "frequency"}, {"from", 1}, {"max", 1}}) == (Calls{"1Q0ABC"}));
    CHECK(with({{"from", 99}}).empty());
    CHECK(h.screen->listen("open", {{"show", "x"}}) != "");

    // Once a minute, and none when everybody is gone.
    const int before = h.site.count("/hamqth");
    h.until([] { return false; }, 2000);  // four minutes
    const int in_four_minutes = h.site.count("/hamqth") - before;
    CHECK(in_four_minutes >= 2 && in_four_minutes <= 5);
    h.screen.reset();
    h.until([] { return false; }, 2000);  // what was looked at without open still counts for a while
    const auto asked_for = [&] { return h.site.count("/hamqth") + h.site.count("/spothole"); };
    const int after = asked_for();
    h.until([] { return false; }, 2000);
    CHECK_EQ(asked_for(), after);
}

void only_the_marks() {
    Here h({{"display.mark_activity", true}});
    h.go();
    CHECK(h.until([&] { return h.stations.spots.size() == 2; }));
    h.until([] { return false; }, 3500);  // seven minutes
    CHECK(h.site.count("/hamqth") >= 2 && h.site.count("/hamqth") <= 4);
}

void counted_for_bands() {
    Here h;
    h.go();
    CHECK_EQ(h.screen->listen("open", {{"for", "bands"}}), "");
    CHECK(h.until([&] {
        const json c = h.screen->look("counts")["counts"];
        return c.size() == 1 && c[0]["stations"] == 2;
    }));
    const json c = h.screen->look("counts");
    CHECK_EQ(c["counts"][0]["band"], "20m");
    CHECK_EQ(c["counts"][0]["span_min"], 30);
    CHECK(h.until([&] { return h.screen->look("counts")["places"].size() == 1; }));
    CHECK_EQ(h.screen->look("counts")["places"][0]["stations"], 2);
    CHECK(h.site.asked("/hamqth/api/v2/rbn")[0].path.find("maxAge=1800&fromCont=EU") != std::string::npos);
    CHECK_EQ(h.screen->listen("open", {{"for", "bands"}, {"nearby", false}}), "");
    CHECK(h.until([&] { return h.screen->look("counts", {{"nearby", false}})["counts"].size() == 2; }));
    h.screen->listen("close");
}

void without_a_town() {
    Here h;
    h.stations.home("");
    h.go();
    h.screen->listen("open", nearby);
    CHECK(h.until([&] { return h.calls(everyone).size() == 2; }));
    CHECK(h.site.asked("/hamqth")[0].path.ends_with("limit=200"));  // not even a continent
    CHECK_EQ(h.screen->look("state")["continent"], "");
    CHECK(h.calls(nearby).empty());
    // And then there is one.
    h.stations.home("IO91WM");
    CHECK(h.until([&] { return h.calls(nearby) == Calls{"1Q0ABC"}; }));
    // Moved to Japan: what was heard here isn't near any more.
    h.stations.home("PM95", "JP", 35.7, 139.7);
    CHECK(h.until([&] { return h.calls(nearby) == Calls{"2Q0ABC"}; }));
    CHECK_EQ(h.screen->look("state")["continent"], "AS");
}

void things_go_wrong() {
    Here h;
    h.go();
    h.network = false;
    h.screen->listen("open", nearby);
    CHECK_EQ(h.screen->look("state")["state"], "no_internet");
    h.network = true;
    h.site.answer("/hamqth/api/v2/spots", "<html>Down</html>");
    CHECK(h.until([&] { return h.screen->look("state")["state"] == "no_answer"; }));
    CHECK(h.calls(everyone).empty());
    const int asked = h.site.count("/hamqth");
    h.until([] { return false; }, 2000);
    CHECK(h.site.count("/hamqth") - asked <= 2);  // leaves it alone
}

// The site has dropped one of the two things it's asked for. The other still comes, once a minute.
void half_of_it_is_gone() {
    Here h;
    h.site.answer("/hamqth/api/v2/rbn", [](const Asked&) { return Answered{404, "{}"}; });
    h.go();
    h.screen->listen("open", nearby);
    h.screen->listen("open", {{"for", "bands"}});
    CHECK(h.until([&] { return h.calls(nearby) == Calls{"1Q0ABC"}; }));
    h.until([] { return false; }, 2500);  // five minutes
    CHECK_EQ(h.site.count("/hamqth/api/v2/rbn"), 1);
    CHECK(h.site.count("/hamqth/api/v2/spots") >= 4);
    CHECK_EQ(h.screen->look("counts")["counts"][0]["stations"], 1);
}

// A service that starts again still has them, and says nothing twice.
void started_again() {
    Here h;
    h.go();
    h.screen->listen("open", nearby);
    CHECK(h.until([&] { return h.calls(nearby).size() == 1; }));
    h.end();
    h.network = false;
    h.begin(activity_part);
    CHECK(h.until([&] { return h.screen->ask(ox::Door::look, "reports", nearby).ok; }));
    CHECK(h.calls(nearby) == Calls{"1Q0ABC"});
}

// The hour is over.
void forgotten() {
    Here h(json::object(), 3600);
    h.go();
    h.screen->listen("open", nearby);
    CHECK(h.until([&] { return h.calls(nearby).size() == 1; }));
    h.network = false;
    CHECK(h.until([&] { return h.calls(nearby).empty(); }));
}
}  // namespace

int main() {
    quiet();
    looked_at();
    only_the_marks();
    counted_for_bands();
    without_a_town();
    things_go_wrong();
    half_of_it_is_gone();
    started_again();
    forgotten();
    return checks_failed();
}
