// Bands as the others meet it: what it borrows, and that all of it is given back.
#include <fstream>

#include "../beacons.hpp"
#include "online/tests/world.hpp"

using namespace ox::online;
using namespace ox::online::bands;

namespace {
// As much of Digital as Check bands uses. It reads each turn twice, before its end and after it, and forgets
// a turn when the radio was turned before that.
struct PretendDigital {
    PretendDigital(ox::Loop& loop, const FastTime& time, PretendRadio& radio)
        : loop(loop), time(time), radio(radio), bus(loop), me(bus, "Digital") {
        me.look("state", [this](const json&, const ox::Caller&) { return state; });
        me.look("places", [](const json& a, const ox::Caller&) -> json {
            CHECK_EQ(a.at("mode"), "ft8");
            json all = json::array();
            for (const auto& [band, hz] : bands)
                all.push_back({{"band", band}, {"hz", hz}, {"mode", "usb-d"}});
            return {{"low_hz", 100}, {"high_hz", 3000}, {"places", all}};
        });
        me.listen("open", [this](const json& a, const ox::Caller&) -> json {
            if (!refuses.empty()) throw ox::Refused(refuses);
            CHECK_EQ(a.at("mode"), "ft8");
            opened_on = this->radio.state["hz"];
            set({{"mode", "ft8"}, {"by", "online"}, {"doing", "listening"}});
            return nullptr;
        });
        me.listen("close", [this](const json&, const ox::Caller&) -> json {
            closed = true;
            set({{"mode", nullptr}, {"by", ""}, {"doing", ""}});
            return nullptr;
        });
        timer = loop.every(ox::Millis(5), [this] { tick(); });
        me.start();
    }
    ~PretendDigital() { loop.cancel(timer); }
    void set(const json& changes) {
        state.update(changes);
        me.changed("state", state);
    }
    void tick() {
        if (state["mode"].is_null()) return;
        const double in_turn = std::fmod(time.now(), 15);
        const auto turn = static_cast<int64_t>(time.now() / 15);
        const int64_t hz = radio.state["hz"];
        if (turn != turn_) {
            turn_ = turn;
            turn_hz_ = began_hz_;
            began_hz_ = hz;
        }
        // Retuned up to three seconds after it began, a turn still counts for the new band.
        if (in_turn < 3) began_hz_ = hz;
        const bool after = in_turn > 0.3 && in_turn < 1.8 && turn_hz_, before = in_turn > 12 && in_turn < 14;
        if (after_ && !after) (turn_hz_ == hz ? read : lost).push_back(turn_hz_);
        after_ = after;
        const char* const doing = after || before ? "reading" : "listening";
        if (state["doing"] != doing) set({{"doing", doing}});
    }

    static inline const std::vector<std::pair<std::string, int64_t>> bands{
        {"160m", 1840000}, {"80m", 3573000}, {"20m", 14074000}};
    ox::Loop& loop;
    const FastTime& time;
    PretendRadio& radio;
    ox::Bus bus;
    ox::Service me;
    json state{{"mode", nullptr}, {"by", ""}, {"band", ""}, {"doing", ""}, {"notice", nullptr}};
    std::string refuses;
    std::vector<int64_t> read, lost;
    int64_t opened_on = 0;
    bool closed = false;

private:
    int64_t turn_ = 0, turn_hz_ = 0, began_hz_ = 0;
    bool after_ = false;
    ox::Loop::Id timer = 0;
};

struct Here : World {
    explicit Here(double speed = 30, double began = new_years_eve)
        : World(speed, json::object(), began), radio(loop), digital(loop, time, radio), logbook(loop) {
        stations.home("IO91WM");
        start();
        CHECK(until([&] { return screen->them_there && look()["cannot_check"] == ""; }));
    }
    void start() {
        begin(bands_part);
        screen = std::make_unique<Person>(loop, "Bands", "Display");
        CHECK(until([&] { return screen->them_there; }));
    }
    json look() { return screen->look("state"); }
    bool back() {
        return until([&] { return radio.state["borrowed"].is_null(); }) && radio.state["hz"] == 14'200'000 &&
               radio.state["mode"] == "usb";
    }

    PretendRadio radio;
    PretendDigital digital;
    PretendLogbook logbook;
    std::unique_ptr<Person> screen;
};

void all_bands_checked() {
    Here h(20);
    h.digital.set({{"mode", nullptr}});
    CHECK_EQ(h.look()["checked"], 0);
    CHECK_EQ(h.screen->listen("check", {{"on", true}}), "");
    CHECK(h.until([&] { return h.look()["checking"]["number"] == 1; }));
    const json borrowed = h.radio.last("borrow");
    CHECK_EQ(borrowed["no_sending"], true);  // nothing that is opened here may ever send
    CHECK_EQ(borrowed["touch"], "end");
    CHECK_EQ(borrowed["speaker"], false);
    CHECK(h.until([&] { return h.radio.last("filter") == json{{"low_hz", 100}, {"high_hz", 3000}}; }));
    CHECK_EQ(h.radio.last("receive"),
             (json{{"radio.nr", false}, {"radio.nb", false}, {"radio.notch", false}}));
    CHECK_EQ(h.digital.opened_on, 1840000);
    const json c = h.look()["checking"];
    CHECK_EQ(c["band"], "160m");
    CHECK_EQ(c["of"], 3);
    const double left = c["ends_time"].get<double>() - h.time.now();
    CHECK(left > 60 && left < 110);

    CHECK(h.until([&] { return h.look()["checking"].is_null(); }, 15'000));
    CHECK(h.back());
    CHECK(h.digital.closed);
    CHECK_EQ(h.look()["stopped"], "");
    CHECK(h.look()["checked"].get<double>() > h.time.began);
    CHECK_EQ(h.radio.tuned().size(), 3u);
    // Two turns on each, and none of them lost by going on too soon.
    // When it began right at the beginning of a turn, that one counts on the first band as well.
    for (const auto& [band, hz] : PretendDigital::bands) {
        const auto read = std::count(h.digital.read.begin(), h.digital.read.end(), hz);
        CHECK(read == 2 || (read == 3 && band == "160m"));
    }
    CHECK_EQ(h.digital.lost.size(), 0u);
}

// However it ends, the radio is as it was, and Bands says why.
void check_ends() {
    const auto ends = [](const std::function<void(Here&)>& by, const std::string& why) {
        Here h;
        CHECK_EQ(h.screen->listen("check", {{"on", true}}), "");
        CHECK(h.until([&] { return h.look()["checking"]["number"] == 1; }));
        by(h);
        CHECK(h.until([&] { return h.look()["checking"].is_null(); }));
        CHECK(h.back());
        CHECK_EQ(h.look()["stopped"], why);
        CHECK_EQ(h.look()["checked"], 0);
    };
    ends([](Here& h) { h.screen->listen("check", {{"on", false}}); }, "");
    ends([](Here& h) { h.radio.touched(); }, "Somebody took the radio back.");
    ends([](Here& h) { h.digital.set({{"notice", "No sound from the radio."}}); },
         "Check stopped: no sound from the radio.");
    ends([](Here& h) { h.digital.set({{"by", "display"}}); }, "Digital modes has the radio.");
    ends([](Here& h) { h.screen->listen("close"); }, "");
}

void the_screen_is_gone() {
    Here h;
    h.screen->listen("check", {{"on", true}});
    CHECK(h.until([&] { return h.look()["checking"]["number"] == 1; }));
    Person other(h.loop, "Bands");
    CHECK(h.until([&] { return other.them_there; }));
    h.screen.reset();
    CHECK(h.back());
    CHECK(other.look("state")["checking"].is_null());
}

void online_is_gone() {
    Here h;
    h.screen->listen("check", {{"on", true}});
    CHECK(h.until([&] { return h.look()["checking"]["number"] == 1; }));
    h.end();
    CHECK(h.back());
}

void cannot() {
    Here h;
    const auto check = [&] { return h.screen->listen("check", {{"on", true}}); };
    h.radio.set({{"sending", {{"id", 1}}}});
    CHECK(h.until([&] { return h.look()["cannot_check"] == "transmitting"; }));
    CHECK_EQ(check(), "Wait until the radio has finished sending.");
    h.radio.set({{"sending", nullptr}, {"borrowed", {{"by", "scanner"}, {"why", "scan"}}}});
    CHECK(h.until([&] { return h.look()["cannot_check"] == "busy"; }));
    CHECK_EQ(check(), "Something else is using the radio. Stop it first.");
    h.radio.set({{"borrowed", {{"by", "mcp"}, {"why", "listen"}}}});
    CHECK(h.until([&] { return h.look()["cannot_check"] == ""; }));  // a person comes first
    h.radio.set({{"borrowed", nullptr}});
    CHECK_EQ(h.radio.count("borrow"), 0);

    // Radio says no all the same, and Digital.
    h.radio.refuses["borrow"] = "Not now.";
    CHECK_EQ(check(), "");
    CHECK(h.until([&] { return h.look()["stopped"] == "Not now."; }));
    h.radio.refuses.clear();
    h.digital.refuses = "Close it first.";
    CHECK_EQ(check(), "");
    CHECK(h.until([&] { return h.look()["stopped"] == "Close it first."; }));
    CHECK(h.back());
}

void without_a_clock() {
    FastTime old(0, 1);
    World w(1, json::object(), 1'000'000);
    PretendRadio radio(w.loop);
    w.begin(bands_part);
    Person screen(w.loop, "Bands", "Display");
    CHECK(w.until([&] { return screen.them_there && screen.look("state")["cannot_check"] == "clock"; }));
    CHECK_EQ(screen.listen("check", {{"on", true}}),
             "The clock isn't set, so FT8 can't be read. Settings, System, Clock.");
    CHECK_EQ(screen.listen("listen", {{"on", true}}),
             "The clock isn't set, so it can't tell the beacons apart.");
    CHECK(screen.look("beacons")["now"].is_null());
    CHECK(screen.look("state")["day_here"].is_null());
}

// What MCP can reach never moves the radio, and never ends what a person has started.
void not_for_mcp() {
    Here h;
    Person mcp(h.loop, "Bands", "Mcp");
    CHECK(h.until([&] { return mcp.them_there; }));
    CHECK_EQ(mcp.listen("open"), "");
    for (const auto& [action, args] : std::map<std::string, json>{{"check", {{"on", true}}},
                                                                  {"listen", {{"on", true}}},
                                                                  {"band", {{"name", "20m"}}},
                                                                  {"follow", {{"call", "4U1UN"}}}})
        CHECK(mcp.listen(action, args) != "");
    h.screen->listen("listen", {{"on", true}});
    mcp.listen("close");
    CHECK(mcp.listen("listen", {{"on", false}}) != "");
    CHECK_EQ(mcp.look("beacons")["listening"], true);
    CHECK(h.radio.count("borrow") == 1);
}

// ---- Beacons

const json& beacon(const json& list, const std::string& call) {
    static const json none;
    for (const json& b : list["beacons"])
        if (b["call"] == call) return b;
    CHECK(false);
    return none;
}

void beacons_are_heard() {
    Here h(20);
    h.screen->listen("band", {{"name", "20m"}});
    CHECK_EQ(h.screen->listen("listen", {{"on", true}}), "");
    CHECK(h.until([&] { return h.radio.state["hz"] == 14'100'000; }));
    CHECK_EQ(h.radio.state["mode"], "cw");
    const json borrowed = h.radio.last("borrow");
    CHECK_EQ(borrowed["no_sending"], true);
    CHECK_EQ(borrowed["speaker"], true);
    json b = h.screen->look("beacons");
    CHECK_EQ(b["listening"], true);
    CHECK_EQ(b["band_choice"], "20m");
    CHECK(h.until([&] { return h.screen->look("beacons")["now"].is_object(); }));
    CHECK_EQ(h.screen->look("beacons")["now"]["band"], "20m");

    // The meter goes up for one of them.
    const double from = h.time.now();
    const auto loud = h.loop.every(ox::Millis(5), [&] {
        const bool finland = beacon_on(0, h.time.now()) == 13;
        h.radio.meter((finland && std::fmod(h.time.now(), 10) < 5 ? -70 : -110) +
                      std::sin(h.time.now() * 50));
    });
    CHECK(h.until([&] { return beacon(h.screen->look("beacons"), "OH2B")["bands"][0]["heard"] == true; },
                  15'000));
    h.loop.cancel(loud);
    b = h.screen->look("beacons");
    const json here = beacon(b, "OH2B")["bands"][0];
    CHECK(here["when"].get<double>() >= from - 10);
    CHECK(here["snr_db"].get<int>() > 25);
    CHECK_EQ(here["power_w"], 0.1);
    CHECK_EQ(beacon(b, "OH2B")["bands"][1]["when"], 0);
    CHECK_EQ(b["beacons"][0]["call"], "OH2B");  // the nearest to London
    CHECK(b["beacons"][0]["km"].get<double>() > 1700);

    // Followed to another band, and back.
    CHECK_EQ(h.screen->listen("follow", {{"call", "JA2IGY"}}), "");
    CHECK_EQ(h.screen->look("beacons")["following"], "JA2IGY");
    CHECK(h.until([&] { return h.radio.state["hz"] == 28'200'000; }, 15'000));
    CHECK(h.until([&] { return h.radio.state["hz"] == 14'100'000; }, 15'000));
    CHECK(h.screen->listen("follow", {{"call", "1Q0ABC"}}) != "");
    CHECK(h.screen->listen("band", {{"name", "40m"}}) != "");

    CHECK_EQ(h.screen->listen("listen", {{"on", false}}), "");
    CHECK(h.back());
    CHECK_EQ(h.screen->look("beacons")["listening"], false);

    // A new start of the service keeps the scores.
    h.screen.reset();
    h.end();
    h.start();
    CHECK_EQ(beacon(h.screen->look("beacons"), "OH2B")["bands"][0]["heard"], true);
}

// One ends the other, as there is only one radio.
void only_one() {
    Here h;
    h.screen->listen("listen", {{"on", true}});
    CHECK(h.until([&] { return h.radio.state["mode"] == "cw"; }));
    CHECK_EQ(h.screen->listen("check", {{"on", true}}), "");
    CHECK(h.until([&] { return h.look()["checking"]["number"] == 1; }));
    CHECK_EQ(h.screen->look("beacons")["listening"], false);
    CHECK_EQ(h.screen->listen("listen", {{"on", true}}), "");
    CHECK(h.until([&] { return h.radio.state["mode"] == "cw"; }));
    CHECK(h.look()["checking"].is_null());
    CHECK(h.digital.closed);
    h.radio.touched();
    CHECK(h.until([&] { return h.look()["stopped"] == "Somebody took the radio back."; }));
    CHECK(h.back());
}

// A person, or MCP with a borrow of its own, tunes to a beacon: it's scored all the same.
void heard_by_the_way() {
    Here h(20);
    h.radio.set({{"hz", 18'110'000}, {"mode", "cw"}, {"borrowed", {{"by", "mcp"}, {"why", "listen"}}}});
    const auto loud =
        h.loop.every(ox::Millis(5), [&] { h.radio.meter(std::fmod(h.time.now(), 10) < 5 ? -70 : -110); });
    CHECK(h.until(
        [&] {
            const json all = h.screen->look("beacons");
            for (const json& b : all["beacons"])
                if (b["bands"][1]["heard"] == true) return true;
            return false;
        },
        15'000));
    h.loop.cancel(loud);
    CHECK_EQ(h.radio.count("borrow"), 0);
    CHECK_EQ(h.screen->look("beacons")["listening"], false);
}

// ---- You, and the forecast

void you_hear() {
    Here h;
    const double t = h.time.now();
    h.logbook.hear("1Q0ABC", "20m", 14'074'000, t - 60)["km"] = 700;
    for (int i = 0; i < 1500; ++i) h.logbook.hear("1Q" + std::to_string(i) + "A", "40m", 7'074'000, t - 100);
    h.logbook.hear("1Q9ABC", "15m", 21'074'000, t - 4000);
    CHECK_EQ(h.logbook.reads, 0);  // nobody looks
    h.screen->listen("open");
    const auto band = [&](const std::string& name) {
        for (const json& b : h.screen->look("you"))
            if (b["band"] == name) return b;
        return json();
    };
    CHECK(h.until([&] { return band("40m")["stations"] == 1500; }));
    CHECK_EQ(band("20m")["farthest_km"], 700);
    CHECK(band("20m")["listened"].get<double>() > 0);
    CHECK_EQ(band("15m")["stations"], 0);
    CHECK_EQ(band("15m")["listened"], 0);  // the screen shows "-", not 0
    CHECK_EQ(h.screen->look("you").size(), 11u);

    h.logbook.hear("1Q8ABC", "20m", 14'074'000, h.time.now());
    h.logbook.tell();
    CHECK(h.until([&] { return band("20m")["stations"] == 2; }));

    // A mode of Digital was open there for a while, and heard nobody.
    h.digital.set({{"by", "display"}, {"band", "10m"}});
    CHECK(h.until([&] { return band("10m")["listened"].get<double>() > 0; }));
    CHECK_EQ(band("10m")["stations"], 0);
    h.screen->listen("close");
    const int reads = h.logbook.reads;
    h.logbook.tell();
    h.until([] { return false; }, 300);
    CHECK_EQ(h.logbook.reads, reads);
}

void the_forecast() {
    Here h;
    json s = h.look();
    CHECK_EQ(s["forecast"].size(), 11u);
    CHECK_EQ(s["forecast"][5]["day"], "none");  // VOACAP isn't there
    CHECK_EQ(s["day_here"], false);
    CHECK_EQ(s["sunspots"], 81);
    CHECK(s["k"].is_null() && s["flux"].is_null());
    h.screen.reset();
    h.end();

    // One that says that everything is 20 dB over the noise, in as few lines as are read.
    h.voacap = {h.folder.path + "/voacapl", h.folder.path + "/tables", h.folder.path + "/work"};
    fs::create_directories(h.voacap.tables + "/coeffs");
    std::ofstream(h.voacap.tables + "/coeffs/coeff01w.bin") << "x";
    std::ofstream(h.voacap.program) << R"(#!/bin/sh
echo run >> "$2/runs"
for c in $(seq $((18 * 24))); do
  printf '%66s FREQ\n' ''
  printf '           %5s%5s%5s%5s%5s%5s%5s%5s%5s%5s%5s SNR\n' 54 54 54 54 54 54 54 54 54 54 54
done > "$2/run/deck.out")";
    fs::permissions(h.voacap.program, fs::perms::owner_all);
    h.site.answer("/noaa/products/summary/10cm-flux.json",
                  R"([{"flux":156,"time_tag":"2026-12-31T17:00:00"}])");
    h.start();
    h.until([] { return false; }, 300);
    CHECK(!fs::exists(h.voacap.work + "/runs"));  // nobody looks, so nothing is worked out
    h.screen->listen("open");
    const auto words = [&] { return h.look()["forecast"][5]; };  // 20m
    CHECK(h.until([&] { return words()["day"] == "good"; }));
    CHECK_EQ(words(), (json{{"band", "20m"},
                            {"day", "good"},
                            {"night", "good"},
                            {"near_day", "good"},
                            {"near_night", "good"}}));
    CHECK_EQ(h.look()["forecast"][0]["day"], "none");  // 160m
    h.settings.set({{"transmit.watts", 0.1}});
    CHECK(h.until([&] { return words()["day"] == "poor"; }));  // without working it out again
    CHECK(h.until([&] { return h.look()["flux"] == 156; }));
    CHECK_EQ(h.look()["forecast_from"], 0);  // the others are missing
    std::ifstream runs(h.voacap.work + "/runs");
    std::string line;
    int n = 0;
    while (std::getline(runs, line)) ++n;
    CHECK_EQ(n, 1);
    h.stations.home("PM95", "JP", 35.7, 139.7);
    CHECK(h.until([&] { return h.look()["day_here"] == false && words()["night"] == "poor"; }));
}
}  // namespace

int main() {
    all_bands_checked();
    check_ends();
    the_screen_is_gone();
    online_is_gone();
    cannot();
    without_a_clock();
    not_for_mcp();
    beacons_are_heard();
    only_one();
    heard_by_the_way();
    you_hear();
    the_forecast();
    return checks_failed();
}
