// The modes with turns in the whole service, with a pretend radio, a real PipeWire and the pretend codec: the
// beacon, who was heard in WSPR, and where the mark goes.
#include <algorithm>
#include <cmath>

#include "digital/digital.hpp"
#include "digital/tests/pretend.hpp"
#include "digital/turns/spots.hpp"
#include "sound/ears.hpp"

using namespace ox::digital;
using ox::Answer, ox::Bus, ox::Caller, ox::json, ox::Loop, ox::Player, ox::Service, ox::wait_for;

namespace {
struct Bench {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Person display{loop, "Display"};
    Bus bus{loop};
    double clock_add = 0;
    std::unique_ptr<Digital> digital;

    explicit Bench(const json& me = json::object()) {
        settings.values.update(me);
        radio.me.start();
        digital = std::make_unique<Digital>(bus, Clock([this] { return now(); }));
        settings.me.start();
        CHECK(wait_for(loop, 5000, [&] {
            std::optional<bool> ok;
            display.digital->look("state", json::object(), [&](const Answer& a) { ok = a.ok; });
            wait_for(loop, 1000, [&] { return ok.has_value(); });
            return ok.value_or(false);
        }));
    }
    double now() const { return Clock().now() + clock_add; }
    // It's so many seconds before the next turn.
    void before_a_turn(double s, double turn_s) {
        clock_add = 0;
        clock_add = turn_at(now(), turn_s).ends() - s - now();
    }
    void open(const std::string& mode) {
        CHECK_EQ(display.listen("open", {{"mode", mode}}), "");
        CHECK(wait_for(loop, 2000, [&] { return digital->radio().value("mode", "") == "usb-d"; }));
        wait_for(loop, 30);
    }
    bool is(const std::string& part, const json& want, int limit = 4000) {
        return wait_for(loop, limit, [&] { return display.state(part) == want; });
    }
    bool told(const std::string& words) {
        return std::find(display.told.begin(), display.told.end(), words) != display.told.end();
    }
};

void the_modes() {
    Bench b;
    for (const std::string mode : {"ft8", "ft4", "ft2", "js8", "wspr"}) {
        const json places = b.display.look("places", {{"mode", mode}, {"kind", ""}});
        CHECK(places["places"].size() >= 9);
        b.open(mode);
        CHECK_EQ(b.display.state("mode"), mode);
        CHECK(b.display.state("turn_s").get<double>() > 0);
        CHECK(b.display.state("can_send").is_null());
        CHECK_EQ(b.display.listen("clear_spot"), "No free place was found yet.");
    }
    CHECK_EQ(b.radio.last("filter"), (json{{"low_hz", 1400}, {"high_hz", 1600}}));
    CHECK_EQ(b.display.state("watts"), 0.2);
    for (const std::string speed : {"normal", "fast", "turbo", "slow"})
        CHECK_EQ(b.display.listen("open", {{"mode", "js8"}, {"kind", speed}}), "");
    CHECK_EQ(b.display.state("watts"), 5.0);
}

void the_beacon() {
    Bench b;
    CHECK_EQ(b.display.send("beacon", {{"every", 5}}), "Open WSPR first.");
    b.open("ft8");
    CHECK_EQ(b.display.send("beacon", {{"every", 5}}), "Open WSPR first.");
    b.before_a_turn(3, 120);
    b.open("wspr");
    json spots = b.display.look("spots");
    CHECK(spots == json({{"spots", json::array()}, {"send_every", 0}, {"next_time", nullptr}, {"every", 5}}));
    for (const int every : {1, -3, 11}) CHECK(!b.display.send("beacon", {{"every", every}}).empty());
    CHECK_EQ(b.display.send("beacon", {{"every", 0}}), "");
    CHECK_EQ(b.display.state("doing"), "listening");

    Person mcp(b.loop, "Mcp");
    CHECK(!mcp.send("beacon", {{"every", 3}}).empty());
    CHECK(!mcp.send("beacon", {{"every", 0}}).empty());

    const double turn = turn_at(b.now(), 120).ends();
    CHECK_EQ(b.display.send("beacon", {{"every", 3}}), "");
    CHECK_EQ(b.display.state("doing"), "armed");
    spots = b.display.look("spots");
    CHECK_EQ(spots["send_every"], 3);
    CHECK_EQ(spots["next_time"], turn);
    CHECK_EQ(b.radio.count("start"), 0);
    // It begins a second into the turn, with the power in its words.
    CHECK(wait_for(b.loop, 7000, [&] { return b.radio.count("start") == 1; }));
    CHECK(std::abs(b.now() - turn - 1) < 0.6);
    CHECK_EQ(b.radio.last("start")["watts"], 0.2);
    CHECK(wait_for(b.loop, 2000, [&] { return b.display.look("spots")["next_time"] != turn; }));
    // Then it waits for one that isn't the next.
    const double next = b.display.look("spots")["next_time"];
    CHECK(next >= turn + 240 && next <= turn + 480);
    CHECK_EQ(b.display.state("doing"), "armed");

    CHECK_EQ(b.display.send("stop"), "");
    spots = b.display.look("spots");
    CHECK_EQ(spots["send_every"], 0);
    CHECK(spots["next_time"].is_null());
    CHECK_EQ(spots["every"], 3);  // the button goes on saying it
    CHECK_EQ(b.display.state("doing"), "listening");

    // It sends with the power that it says, so with the one it had when the message was made. And it ends
    // with the mode.
    b.before_a_turn(20.5, 120);
    CHECK_EQ(b.display.send("beacon", {{"every", 2}}), "");
    CHECK_EQ(b.display.send("watts", {{"watts", 5}}), "");
    wait_for(b.loop, 1500);
    CHECK_EQ(b.display.send("watts", {{"watts", 1}}), "");
    b.before_a_turn(1, 120);
    CHECK(wait_for(b.loop, 5000, [&] { return b.display.state("doing") == "sending"; }));
    CHECK_EQ(b.radio.last("start")["watts"], 5.0);
    CHECK(b.display.state("sending").dump().find(" 37") != std::string::npos);
    b.open("ft8");
    CHECK_EQ(b.display.look("spots")["send_every"], 0);

    // Another band, and the dial turned by hand, end it. Nobody pressed for sending there.
    for (const bool by_hand : {false, true}) {
        b.open("wspr");
        b.display.told.clear();
        CHECK_EQ(b.display.send("beacon", {{"every", 2}}), "");
        CHECK_EQ(b.display.state("doing"), "armed");
        if (by_hand)
            b.radio.set({{"hz", b.radio.state["hz"].get<int64_t>() + 50'000}});
        else
            CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
        CHECK(b.is("doing", "listening"));
        CHECK_EQ(b.display.look("spots")["send_every"], 0);
        CHECK(wait_for(b.loop, 1000, [&] { return !b.display.told.empty(); }));
        CHECK_EQ(b.display.told.at(0), "The frequency changed, so WSPR stopped sending.");
    }
}

void without_a_grid_square() {
    Bench b({{"me.grid", ""}});
    b.open("wspr");
    CHECK_EQ(b.display.send("beacon", {{"every", 5}}),
             "Choose your town first, in Settings, System, Grid square.");
}

// Stations and Logbook, as far as they are asked.
struct Others {
    Bus stations_bus, logbook_bus;
    Service stations, logbook;
    json asked = json::array(), heard = json::array();
    explicit Others(Loop& loop)
        : stations_bus(loop),
          logbook_bus(loop),
          stations(stations_bus, "Stations"),
          logbook(logbook_bus, "Logbook") {
        stations.look("country_of", [this](const json& a, const Caller&) -> json {
            asked.push_back(a["calls"]);
            json out = json::array();
            for (const json& call : a["calls"]) {
                if (call == "Q1AAA")
                    out.push_back({{"call", call}, {"name", ""}});
                else
                    out.push_back(
                        {{"call", call}, {"name", "Nowhere"}, {"iso", "XX"}, {"lat", 10.0}, {"lon", 20.0}});
            }
            return out;
        });
        logbook.listen("heard_add", [this](const json& a, const Caller&) -> json {
            heard.insert(heard.end(), a.begin(), a.end());
            return a.size();
        });
        stations.start();
        logbook.start();
    }
};

Row wspr_row(const std::string& text, double time = 1'798'761'600) {
    Row r;
    r.time = time;
    r.text = text;
    r.hz = 1512.4f;
    r.snr_db = -24;
    r.late_s = 0.31f;
    r.drift_hz = -1;
    return r;
}

void who_was_heard() {
    Bench b;
    Others others(b.loop);
    b.open("wspr");
    Spots spots(*b.digital);
    spots.read(wspr_row("Q9XYZ JO22 37"));
    spots.read(wspr_row("Q9XYZ/P 23"));
    spots.read(wspr_row("Q1AAA 27"));
    spots.read(wspr_row("<Q9XYZ/P> JO22AB 23"));
    for (const char* bad :
         {"", "Q9XYZ", "<...> JO22AB 23", "Q9XYZ JO22 XX", "A B C D", "Q9XYZ JO22 99999999999"})
        spots.read(wspr_row(bad));
    CHECK(wait_for(b.loop, 4000, [&] { return !others.asked.empty() && !others.heard.empty(); }));
    wait_for(b.loop, 100);
    const json all = spots.newest_first();
    if (!CHECK_EQ(all.size(), 4u)) return;
    CHECK_EQ(all[3], (json{{"time", 1'798'761'600.0},
                           {"call", "Q9XYZ"},
                           {"grid", "JO22"},
                           {"country", "Nowhere"},
                           {"flag", "XX"},
                           {"lat", 52.5},
                           {"lon", 5.0},
                           {"placed_by", "grid"},
                           {"km", all[3]["km"]},
                           {"power_dbm", 37},
                           {"band", "20m"},
                           {"snr_db", -24},
                           {"drift_hz", -1.0},
                           {"late_s", 0.3},
                           {"hz", 14'097'112}}));
    CHECK(all[3]["km"] > 350 && all[3]["km"] < 450);
    CHECK_EQ(all[2]["placed_by"], "country");
    CHECK_EQ(all[2]["lat"], 10.0);
    CHECK(all[1]["placed_by"].is_null() && all[1]["km"].is_null() && all[1]["country"] == "");
    CHECK_EQ(all[0]["call"], "Q9XYZ/P");
    CHECK_EQ(all[0]["placed_by"], "grid");
    CHECK_EQ(others.asked.size(), 1u);
    CHECK_EQ(others.heard.size(), 4u);
    CHECK_EQ(others.heard[0], (json{{"call", "Q9XYZ"},
                                    {"grid", "JO22"},
                                    {"hz", 14'097'112},
                                    {"mode", "WSPR"},
                                    {"snr", -24},
                                    {"time", 1'798'761'600}}));
    // Never more than 500, and the oldest go.
    for (int i = 0; i < 600; ++i) spots.read(wspr_row("Q9XYZ JO22 37", 1'798'761'600 + i * 120));
    CHECK_EQ(spots.newest_first().size(), 500u);
    CHECK_EQ(spots.newest_first()[0]["time"], 1'798'761'600.0 + 599 * 120);
}

// FT2, as its turns are the shortest: the pretend codec reads somebody at 2,000 Hz in every one.
void the_mark() {
    Bench b;
    std::vector<float> loud;
    for (int i = 0; i < 48000 * 60; ++i) {
        float v = 0;
        for (int hz = 300; hz < 2900; hz += 60)  // everywhere but around 1,000 Hz
            if (std::abs(hz - 1000) > 150)
                v += static_cast<float>(0.01 * std::sin(2 * M_PI * hz * i / 48000.0 + hz));
        loud.push_back(v);
    }
    const Player band(b.loop, "pretend.receiver", 48000, Player::all_of(loud));
    b.open("ft2");
    CHECK_EQ(b.display.listen("clear_spot"), "No free place was found yet.");
    const auto mark = [&] { return b.display.state("mark_hz").get<double>(); };
    const double before = mark();
    CHECK(wait_for(b.loop, 12'000, [&] { return mark() != before; }));
    if (!CHECK(mark() > 850 && mark() < 1000)) std::fprintf(stderr, "it went to %g\n", mark());

    // The person knows better, and is told when there is somebody. It stays all the same.
    CHECK_EQ(b.display.listen("mark", {{"hz", 2010}}), "");
    CHECK(b.is("mark_busy", true, 12'000));
    CHECK(wait_for(b.loop, 6000,
                   [&] { return b.told("Someone else is on your spot. Turn the big knob to move."); }));
    wait_for(b.loop, 4000);
    CHECK_EQ(mark(), 2010.0);
    CHECK_EQ(b.display.told.size(), 1u);  // once
    CHECK_EQ(b.display.listen("clear_spot"), "");
    CHECK(mark() > 850 && mark() < 1000);
    CHECK(b.is("mark_busy", false));

    // On another band it looks for a place by itself again.
    CHECK_EQ(b.display.listen("mark", {{"hz", 2500}}), "");
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
    CHECK(wait_for(b.loop, 12'000, [&] { return mark() > 850 && mark() < 1000; }));
}
}  // namespace

int main() {
    the_modes();
    the_beacon();
    without_a_grid_square();
    who_was_heard();
    the_mark();
    return checks_failed();
}
