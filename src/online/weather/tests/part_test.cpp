// Weather as the screen and the web page meet it, with a pretend Open-Meteo, a pretend Radio and a pretend
// Digital.
#include "online/tests/world.hpp"
#include "samples.hpp"

using namespace ox::online;
using namespace ox::online::weather;

namespace {
struct PretendDigital {
    PretendDigital(ox::Loop& loop, PretendRadio& radio) : radio(radio), bus(loop), me(bus, "Digital") {
        me.look("state", [this](const json&, const ox::Caller&) { return state; });
        me.look("chart", [this](const json&, const ox::Caller&) { return chart; });
        me.look("warnings", [this](const json&, const ox::Caller&) { return warnings; });
        me.look("places", [](const json&, const ox::Caller&) -> json {
            return {{"low_hz", 100}, {"high_hz", 3000}, {"places", json::array()}};
        });
        me.listen("open", [this](const json& a, const ox::Caller&) -> json {
            if (!refuses.empty()) throw ox::Refused(refuses);
            opened.push_back(a);
            opened.back()["hz"] = this->radio.state["hz"];
            set({{"mode", a["mode"]}, {"by", "online"}});
            return nullptr;
        });
        me.listen("close", [this](const json&, const ox::Caller&) -> json {
            ++closed;
            set({{"mode", nullptr}, {"by", ""}});
            return nullptr;
        });
        me.start();
    }
    void set(const json& changes) {
        state.update(changes);
        me.changed("state", state);
    }
    void draws(const json& c) { me.changed("chart", chart = c); }
    void reads(const json& w) {
        warnings.insert(warnings.begin(), w);
        me.changed("warnings");
    }
    PretendRadio& radio;
    ox::Bus bus;
    ox::Service me;
    json state{{"mode", nullptr}, {"by", ""}}, chart, warnings = json::array();
    std::vector<json> opened;
    int closed = 0;
    std::string refuses;
};

constexpr double midnight = 1798761600;  // 2027-01-01, 00:00 UTC

struct Here : World {
    explicit Here(double speed = 60, double began = new_years_eve, bool at_home = true)
        : World(speed, json::object(), began),
          radio(loop),
          digital(std::make_unique<PretendDigital>(loop, radio)) {
        if (at_home) home();
        site.answer("/open_meteo/v1/forecast", [this](const Asked&) { return answer; });
    }
    void home() {
        stations.home("IO91WM", "GB", 51.4779, -0.0015);
        stations.place["town"] = "Greenwich";
        stations.me.changed("place", stations.place);
    }
    void go() {
        screen.reset();
        begin(weather_part);
        screen = std::make_unique<Person>(loop, "Weather", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    void pause(int ms) {
        until([] { return false; }, ms);
    }
    json forecast() { return screen->look("forecast"); }
    bool says(const std::string& state) {
        return until([&] { return forecast()["state"] == state; });
    }
    std::string receiving() { return screen->look("receiving")["what"]; }
    int asked() const { return site.count("/open_meteo"); }
    Answered answer{200, a_forecast};
    PretendRadio radio;
    std::unique_ptr<PretendDigital> digital;
    std::unique_ptr<Person> screen;
};

// ---- The forecast

void looked_at() {
    Here h(900);
    h.go();
    h.pause(1500);
    CHECK_EQ(h.asked(), 0);  // nobody looks
    CHECK_EQ(h.screen->listen("open", {{"view", "charts"}}), "");
    h.pause(1500);
    CHECK_EQ(h.asked(), 0);  // not at this
    CHECK_EQ(h.screen->listen("open", {{"view", "forecast"}}), "");
    CHECK(h.says("ok"));
    json f = h.forecast();
    CHECK_EQ(f["place"], "Greenwich");
    CHECK_EQ(f["now"]["temp_c"], 4.5);
    CHECK_EQ(f["days"].size(), 6u);
    CHECK_EQ(f["credit"], "Weather data by Open-Meteo.com");
    CHECK_EQ(f["take_care"], nullptr);
    const Asked first = h.site.asked("/open_meteo")[0];
    CHECK(first.path.starts_with("/open_meteo/v1/forecast?latitude=51.5&longitude=0.0&"));
    for (const char* personal : {"IO91", "51.47", "0.0015", "Greenwich"})
        CHECK(first.whole.find(personal) == std::string::npos);
    // Every quarter of an hour.
    const double since = h.time.now();
    CHECK(h.until([&] { return h.asked() == 3; }));
    CHECK(h.time.now() - since > 1500 && h.time.now() - since < 3000);

    // It's still there when this service starts again, and isn't asked for once more.
    h.network = false;
    h.end();
    h.go();
    f = h.forecast();
    CHECK_EQ(f["state"], "no_internet");
    CHECK_EQ(f["now"]["temp_c"], 4.5);
    CHECK(f["updated"] > new_years_eve);
    // But it isn't the one for the other end of the country.
    h.stations.home("IO85", "GB", 55.9, -3.2);
    CHECK(h.until([&] { return h.forecast()["now"].is_null(); }));
}

void failing() {
    Here h(300, new_years_eve, false);
    h.go();
    h.screen->listen("open");
    CHECK(h.says("no_place"));
    CHECK_EQ(h.screen->listen("update"), "Choose your town first, in Settings, System, Grid square.");
    h.answer = {500, "Down"};
    h.home();
    CHECK(h.says("no_answer"));
    CHECK(h.forecast()["again"] > h.time.now());
    h.answer = {200, "<html>"};
    CHECK(h.until([&] { return h.asked() == 2; }));
    CHECK(h.says("no_answer"));
    h.answer = {200, a_forecast};
    CHECK(h.says("ok"));
    CHECK_EQ(h.screen->listen("update"), "It's up to date.");
    h.pause(300);
    const int before = h.asked();
    CHECK_EQ(h.screen->listen("update"), "");
    CHECK(h.until([&] { return h.asked() == before + 1; }));
    // Afterwards it isn't asked while nobody looks.
    h.screen.reset();
    h.pause(500);
    const int then = h.asked();
    h.pause(4000);
    CHECK_EQ(h.asked(), then);
}

// ---- The radio

void charts_by_the_timetable() {
    Here h(300, midnight + 300);  // in the middle of Northwood's first chart
    h.go();
    CHECK_EQ(h.screen->listen("listen", {{"what", "charts"}}), "Open Weather first.");
    h.screen->listen("open", {{"view", "charts"}});
    h.radio.set({{"sending", {{"by", "person"}}}});
    CHECK(h.until([&] {
        return h.screen->listen("listen", {{"what", "charts"}}) ==
               "Wait until the radio has finished sending.";
    }));
    h.radio.set({{"sending", nullptr}});
    CHECK(h.until([&] { return h.screen->listen("listen", {{"what", "charts"}}).empty(); }));
    CHECK(h.until([&] { return h.digital->opened.size() == 1; }));
    CHECK_EQ(h.digital->opened[0], json({{"mode", "wefax"}, {"kind", "now"}, {"hz", 2'617'000}}));
    CHECK_EQ(h.radio.last("borrow")["why"], "weather");
    CHECK_EQ(h.radio.last("borrow")["no_sending"], true);
    CHECK_EQ(h.radio.last("borrow")["touch"], "end");
    CHECK_EQ(h.radio.last("tune")["mode"], "usb");
    json r = h.screen->look("receiving");
    CHECK_EQ(r["what"], "charts");
    CHECK_EQ(r["hz"], 2'618'500);
    CHECK_EQ(r["station"], "Northwood");

    // One comes in. It was joined, so the timetable knows it by when it began and not by when it was found.
    const double began = h.time.now();
    h.digital->draws(a_chart("chart-1.png", midnight + 20, 2'617'000, 400, nullptr));
    CHECK(h.until([&] { return !h.screen->look("charts")["coming_in"].is_null(); }));
    json c = h.screen->look("charts")["coming_in"];
    CHECK_EQ(c["title"], "Surface analysis for 18 UTC");
    CHECK_EQ(c["row"], 0);
    CHECK(c["percent"] > 30 && c["percent"] < 99);
    CHECK_EQ(c["file"], "chart-1.png");
    h.digital->draws(a_chart("chart-1.png", midnight + 20, 2'617'000, 1300, 75));
    CHECK(h.until([&] { return h.screen->look("charts")["coming_in"].is_null(); }));
    c = h.screen->look("charts");
    CHECK_EQ(c["rows"][0]["charts"][0]["file"], "chart-1.png");
    CHECK_EQ(c["area"], "Europe");
    CHECK_EQ(c["frequency"], 0);
    CHECK_EQ(c["areas"].size(), 7u);
    CHECK_EQ(c["frequencies"].size(), 7u);
    CHECK_EQ(c["next"]["station"], "Northwood");
    CHECK(h.time.now() - began < 300);

    // A frequency of its own, and back to the timetable, without giving the radio back in between.
    CHECK_EQ(h.screen->listen("frequency", {{"hz", 3'855'000}}), "");
    CHECK(h.until([&] { return h.radio.state["hz"] == 3'853'500; }));
    CHECK_EQ(h.screen->listen("frequency", {{"hz", 9'110'000}}), "There are no charts on that frequency.");
    CHECK_EQ(h.screen->listen("area", {{"name", "Boston"}}), "");
    CHECK(h.until([&] { return h.radio.state["hz"] == 4'233'500 || h.radio.state["hz"] == 9'108'500; }));
    CHECK_EQ(h.radio.count("give_back"), 0);
    CHECK_EQ(h.radio.count("borrow"), 1);

    // Ship warnings take its place.
    CHECK_EQ(h.screen->listen("listen", {{"what", "ships"}}), "");
    CHECK(h.until([&] { return h.digital->opened.size() == 2; }));
    CHECK_EQ(h.digital->opened[1], json({{"mode", "navtex"}, {"hz", 517'000}}));
    CHECK_EQ(h.receiving(), "ships");
    CHECK_EQ(h.screen->listen("channel", {{"hz", 490'000}}), "");
    CHECK(h.until([&] { return h.radio.state["hz"] == 489'000; }));
    h.digital->reads(a_warning("E", 23, h.time.now(), "GALE WARNING"));
    CHECK(h.until([&] { return h.screen->look("ships")["messages"].size() == 1; }));
    json w = h.screen->look("ships");
    CHECK_EQ(w["channel_hz"], 490'000);
    CHECK_EQ(w["messages"][0]["channel_hz"], 490'000);
    CHECK_EQ(h.screen->listen("opened", {{"id", w["messages"][0]["id"]}}), "");
    CHECK_EQ(h.screen->look("ships")["messages"][0]["opened"], true);

    // The screen crashes: the radio is as it was.
    h.screen.reset();
    CHECK(h.until([&] { return h.radio.state["borrowed"].is_null(); }));
    CHECK_EQ(h.radio.state["hz"], 14'200'000);
    CHECK(h.until([&] { return h.digital->state["by"] == ""; }));

    // All of it is still there after a restart.
    h.end();
    h.go();
    CHECK_EQ(h.screen->look("ships"), [&] {
        w["messages"][0]["opened"] = true;
        return w;
    }());
    c = h.screen->look("charts");
    CHECK_EQ(c["area"], "Boston");
    CHECK_EQ(h.receiving(), "");  // never by itself
}

// However it ends, the radio is the person's again, and the screen can say why.
void it_ends() {
    Here h(60, midnight + 300);
    h.go();
    h.screen->listen("open", {{"view", "ships"}});
    const auto begin = [&] {
        CHECK(h.until([&] { return h.screen->listen("listen", {{"what", "ships"}}).empty(); }));
        CHECK(h.until([&] { return h.digital->state["by"] == "online"; }));
    };
    const auto ends = [&](const std::string& why, int line) {
        check_that(h.until([&] { return h.receiving().empty(); }), why.c_str(), __FILE__, line);
        check_that(h.until([&] { return h.radio.state["borrowed"].is_null(); }), why.c_str(), __FILE__, line);
        check_equal(h.screen->look("receiving")["why"], json(why), "why", __FILE__, line);
    };
    begin();
    h.radio.touched();
    ends("Somebody took the radio back.", __LINE__);
    begin();
    h.digital->set({{"by", "person"}});
    ends("Digital modes has the radio.", __LINE__);
    begin();
    CHECK_EQ(h.screen->listen("listen", {{"what", ""}}), "");
    ends("", __LINE__);
    h.digital->refuses = "Digital modes is open.";
    CHECK_EQ(h.screen->listen("listen", {{"what", "ships"}}), "");
    ends("Digital modes is open.", __LINE__);
    h.digital->refuses.clear();
    h.radio.refuses["borrow"] = "Something else has the radio.";
    CHECK_EQ(h.screen->listen("listen", {{"what", "ships"}}), "");
    ends("Something else has the radio.", __LINE__);
    h.radio.refuses.clear();
    begin();
    h.digital.reset();
    ends("Digital modes stopped.", __LINE__);
    CHECK_EQ(h.screen->listen("listen", {{"what", "ships"}}), "");
    h.screen->listen("close");
    CHECK(h.until([&] { return h.radio.state["borrowed"].is_null(); }));
}

// MCP reads, and doesn't move the radio or keep it.
void mcp() {
    Here h(60, midnight + 300);
    h.go();
    Person other(h.loop, "Weather", "Mcp");
    CHECK_EQ(other.listen("open", {{"view", "ships"}}), "");
    const std::string no = "MCP can't do this. It's for the person who uses the radio.";
    CHECK_EQ(other.listen("listen", {{"what", "ships"}}), no);
    CHECK_EQ(other.listen("listen", {{"what", ""}}), no);
    CHECK_EQ(other.listen("area", {{"name", "Boston"}}), no);
    CHECK_EQ(other.listen("frequency", {{"hz", 0}}), no);
    CHECK_EQ(other.listen("channel", {{"hz", 490'000}}), no);
    CHECK_EQ(other.listen("straighten", {{"station", "Boston"}, {"slide", 1}, {"lean", 1}}), no);
    CHECK_EQ(other.look("ships")["channel_hz"], 518'000);
    h.screen->listen("open", {{"view", "ships"}});
    CHECK(h.until([&] { return h.screen->listen("listen", {{"what", "ships"}}).empty(); }));
    CHECK(h.until([&] { return h.digital->opened.size() == 1; }));
    h.screen->listen("close");  // and MCP still has it open
    CHECK(h.until([&] { return h.radio.state["borrowed"].is_null(); }));
}

void what_the_logbook_shows() {
    Here h(60, midnight + 300);
    h.go();
    h.digital->draws(a_chart("chart-1.png", midnight + 20, 2'617'000));
    CHECK(h.until([&] { return h.screen->look("pictures").size() == 1; }));
    json p = h.screen->look("pictures")[0];
    CHECK_EQ(p["file"], "chart-1.png");
    CHECK(p["path"].get<std::string>().ends_with("/data/ox62/pictures/chart-1.png"));
    CHECK_EQ(p["kind"], "Surface analysis for 18 UTC, Northwood");
    CHECK_EQ(p["hz"], 2'618'500);
    CHECK_EQ(h.screen->change("picture_change", {{"file", "chart-1.png"}, {"name", "Storm"}, {"note", ""}}),
             "");
    CHECK_EQ(h.screen->look("pictures")[0]["name"], "Storm");
    CHECK(!h.screen->change("picture_change", {{"file", "../x"}, {"name", "Storm"}, {"note", ""}}).empty());
    CHECK_EQ(h.screen->change("picture_delete", {{"file", "chart-1.png"}}), "");
    CHECK_EQ(h.screen->change("picture_delete", {{"file", "chart-1.png"}}),
             "That picture isn't there any more.");
    CHECK_EQ(h.screen->look("pictures"), json::array());
    h.end();
    h.go();
    h.pause(300);
    CHECK_EQ(h.screen->look("pictures"), json::array());  // although Digital still says it
    CHECK_EQ(h.screen->listen("straighten", {{"station", "DWD"}, {"slide", -120}, {"lean", 2.5}}), "");
    CHECK_EQ(h.screen->listen("straighten", {{"station", "Nobody"}, {"slide", 0}, {"lean", 0}}),
             "There is no such station.");
    CHECK_EQ(h.screen->look("charts")["straight"]["DWD"], json({{"slide", -120.0}, {"lean", 2.5}}));
}
}  // namespace

int main() {
    looked_at();
    failing();
    charts_by_the_timetable();
    it_ends();
    mcp();
    what_the_logbook_shows();
    return checks_failed();
}
