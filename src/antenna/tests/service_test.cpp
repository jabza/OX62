// What Antenna check does and says while all goes well: the antennas, the doors, what it remembers and who
// may.
#include "bench.hpp"

#include <set>

using namespace ox::antenna;
using ox::Bus, ox::Door, ox::json, ox::Loop, ox::wait_for;

namespace {
void nothing_before_it_knows() {
    Loop loop;
    PretendSettings settings(loop);
    Bus bus(loop);
    Antenna antenna(bus, Bench::pace);
    Person display(loop, "Display");
    const auto there = [&] {
        std::optional<bool> ok;
        display.antenna.look("state", json::object(), [&](const ox::Answer& a) { ok = a.ok; });
        wait_for(loop, 1000, [&] { return ok.has_value(); });
        return ok.value_or(false);
    };
    CHECK(!there());
    settings.begin();
    CHECK(wait_for(loop, 3000, there));
    // There's no Radio yet.
    CHECK_EQ(display.state("cannot_start"), "no_readings");
    CHECK_EQ(display.send("start"), "The radio chip isn't answering.");
}

// What goes to Radio, and what comes of it.
void a_good_antenna() {
    Bench b;
    b.radio.antenna = best_at(14'180'000, 1.0, 0.6);
    json s = b.display.look("state");
    CHECK_EQ(s["band"], "20m");
    CHECK_EQ(s["from_hz"], 14'000'000);
    CHECK_EQ(s["to_hz"], 14'350'000);
    CHECK_EQ(s["words"], (json{{"good", 1.3}, {"fair", 2.2}}));
    CHECK_EQ(s["sending"], false);
    CHECK(s["left_s"].is_null() && s["sending_hz"].is_null() && s["now"].empty());
    CHECK(b.display.look("sweeps").empty());

    b.going();
    CHECK_EQ(b.radio.last("borrow"), (json{{"why", "antenna"}, {"speaker", false}, {"touch", "share"}}));
    CHECK_EQ(b.radio.last("receive"), (json{{"radio.atu", false}}));
    const json start = b.radio.last("start");
    CHECK_EQ(start["why"], "antenna");
    CHECK_EQ(start["sound"], "linux");
    CHECK_EQ(start["watts"], 1.0);
    CHECK(start["hold_ms"].get<int>() <= 1000);
    CHECK(start["at_most_s"].get<int>() <= 180);
    CHECK_EQ(b.radio.state["mode"], "fm");
    CHECK(!b.radio.atu);
    s = b.display.look("state");
    CHECK_EQ(s["sending"], true);
    CHECK_EQ(s["sending_band"], "20m");
    CHECK_EQ(s["sending_number"], 1);
    CHECK_EQ(s["sending_of"], 1);
    CHECK(s["left_s"].get<int>() >= 1);
    CHECK(s["now"]["20m"]["readings"].size() >= 3);
    CHECK_EQ(s["band"], "20m");  // the person's own frequency doesn't move with it
    CHECK_EQ(s["cannot_start"], "");

    CHECK(b.is("sending", false, 15000));
    b.all_is_back();
    CHECK_EQ(b.radio.places.size(), 1u);  // on the air once, and it stayed there
    CHECK(b.radio.moved_on_air);
    CHECK(b.radio.holds > 3);
    CHECK_EQ(b.radio.measured.front(), 14'000'500);
    CHECK_EQ(b.radio.measured.back(), 14'349'500);
    for (const int64_t hz : b.radio.measured) CHECK(!steps_over(hz));
    CHECK_EQ(b.display.state("stopped_by"), "");
    CHECK(b.display.state("now").empty());

    const json last = b.last("20m");
    CHECK_EQ(last["best_word"], "good");
    CHECK_EQ(last["advice"], "good_part");
    CHECK(std::abs(last["best_hz"].get<int64_t>() - 14'180'000) < 8'000);
    CHECK_EQ(last["whole"], true);
    CHECK_EQ(last["readings"].size(), b.radio.measured.size());
    CHECK(last["swept"].get<double>() > 1.7e9);
    CHECK(b.display.look("sweeps")["20m"]["before"].is_null());
}

// A cable with nothing at its end, or with a short in it, and antennas of the wrong length.
void bad_antennas() {
    Bench b;
    const auto says = [&b](AnAntenna antenna) {
        b.radio.antenna = std::move(antenna);
        b.sweep();
        b.all_is_back();
        return b.last("20m").at("advice").get<std::string>();
    };
    CHECK_EQ(says(always(25.5)), "no_match");
    CHECK_EQ(says(best_at(13'800'000, 1.1, 0.3)), "too_long");
    CHECK_EQ(says(best_at(14'600'000, 1.1, 0.3)), "too_short");
    CHECK_EQ(says(always(1.8)), "usable");
}

// Repeat, for somebody who trims a wire, and the sweep before the last one.
void one_that_changes() {
    Bench b;
    CHECK_EQ(b.display.change("width", {{"hz", 20'000}}), "");
    b.radio.antenna = best_at(14'192'000, 1.0, 8);
    CHECK_EQ(b.display.change("repeat", {{"on", true}}), "");
    CHECK_EQ(b.display.send("start"), "");
    const auto best = [&b](const char* which) {
        const json all = b.display.look("sweeps");
        const json one = all.contains("20m") ? all["20m"][which] : json();
        return one.is_object() ? one["best_hz"].get<int64_t>() : 0;
    };
    CHECK(wait_for(b.loop, 15000, [&] { return std::abs(best("last") - 14'192'000) < 1'500; }));
    b.radio.antenna = best_at(14'206'000, 1.0, 8);
    CHECK(wait_for(b.loop, 15000, [&] {
        return std::abs(best("last") - 14'206'000) < 1'500 && std::abs(best("before") - 14'206'000) < 1'500;
    }));
    CHECK_EQ(b.display.state("sending"), true);
    CHECK_EQ(b.radio.count("borrow"), 1);
    CHECK(b.radio.count("start") >= 3);  // each sweep has its own, so that Radio's longest time never ends it
    CHECK(!b.last("20m")["whole"].get<bool>());
    // Taken off, the one that goes on is the last.
    CHECK_EQ(b.display.change("repeat", {{"on", false}}), "");
    CHECK(b.is("sending", false, 15000));
    CHECK_EQ(b.display.state("stopped_by"), "");
    b.all_is_back();
}

void every_band() {
    Bench b;
    // Made for 20 and 10 m, and a switch in the radio that gives nothing out on 30 m.
    b.radio.antenna = [](int64_t hz) {
        if (hz > 10'000'000 && hz < 10'200'000) return 0.0;
        return hz > 14'000'000 && hz < 14'350'000 ? 1.1 : hz > 28'000'000 && hz < 29'700'000 ? 1.25 : 6.0;
    };
    CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
    b.going(50);
    const json s = b.display.look("state");
    CHECK_EQ(s["sending_of"], 11);
    CHECK(s["sending_number"].get<int>() >= 3);
    CHECK(s["now"].contains("160m") && s["now"].contains("80m"));
    CHECK(b.display.look("sweeps").empty());
    CHECK(b.is("sending", false, 30000));
    b.all_is_back();
    // Off and on again for each band, so that no filter changes under power.
    CHECK_EQ(b.radio.places.size(), 11u);
    CHECK_EQ(b.radio.count("start"), 11);
    std::set<std::string> where;
    for (const int64_t hz : b.radio.measured) {
        CHECK(!steps_over(hz));
        const ox::Band* band = ox::band_at(hz, 1);
        CHECK(band != nullptr);
        if (band) where.insert(band->name);
    }
    CHECK_EQ(where.size(), 11u);
    const json all = b.display.look("sweeps");
    CHECK_EQ(all.size(), 11u);
    CHECK_EQ(all["20m"]["last"]["advice"], "good_all");
    CHECK_EQ(all["10m"]["last"]["best_word"], "good");
    CHECK_EQ(all["30m"]["last"]["best_word"], "none");
    CHECK(all["30m"]["last"]["readings"][0]["reading"].is_null());
    CHECK_EQ(all["6m"]["last"]["advice"], "no_match");
    CHECK_EQ(all["20m"]["last"]["readings"].size(), 16u);
}

// Outside the ham bands nothing says where the filters change.
void anywhere() {
    Bench b;
    b.settings.set({{"transmit.allowed", "anywhere"}});
    b.radio.set({{"hz", 9'000'000}, {"send_hz", 9'000'000}});
    CHECK(b.is("band", "elsewhere"));
    CHECK_EQ(b.display.change("width", {{"hz", 20'000}}), "");
    b.going(4);
    CHECK_EQ(b.radio.places.size(), b.radio.measured.size());
    CHECK(!b.radio.moved_on_air);
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(b.is("sending", false));
}

void what_is_chosen() {
    Bench b;
    CHECK_EQ(b.display.state("widths_hz"), (json{200'000, 100'000, 50'000, 20'000}));
    CHECK_EQ(b.display.change("width", {{"hz", 100'000}}), "");
    CHECK_EQ(b.display.state("from_hz"), 14'150'000);
    CHECK_EQ(b.display.state("width_hz"), 100'000);
    CHECK_EQ(b.display.change("width", {{"hz", 30'000}}), "That isn't a part of this band.");
    CHECK_EQ(b.display.change("show", {{"what", "two_bands"}}), "There is One band and All bands.");
    CHECK_EQ(b.display.change("compare", {{"with", "mine"}}),
             "It's compared with the last sweep, the kept one or none.");
    CHECK_EQ(b.display.change("keep"), "There is no whole sweep to keep yet.");
    CHECK_EQ(b.display.change("compare", {{"with", "kept"}}), "");
    CHECK(b.display.change("width", {{"hz", "x"}}) != "");
    CHECK_EQ(b.display.state("width_hz"), 100'000);

    CHECK_EQ(b.display.change("width", {{"hz", 20'000}}), "");
    b.sweep();
    CHECK_EQ(b.display.change("keep"), "");
    CHECK_EQ(b.display.value, (json{{"bands", {"20m"}}}));
    const json first = b.last("20m");
    b.radio.antenna = always(1.9);
    b.going();
    CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "Wait until the sweep is over.");
    CHECK_EQ(b.display.change("width", {{"hz", 0}}), "Wait until the sweep is over.");
    CHECK_EQ(b.display.change("keep"), "Wait until the sweep is over.");
    CHECK_EQ(b.display.send("start"), "Wait until the radio has finished sending.");
    CHECK(b.is("sending", false, 15000));
    const json all = b.display.look("sweeps");
    CHECK_EQ(all["20m"]["kept"], first);
    CHECK_EQ(all["20m"]["before"], first);
    CHECK_EQ(all["20m"]["last"]["best_word"], "fair");

    // All of it is there again after a restart.
    CHECK(wait_for(b.loop, 5000, [&] {
        return b.settings.kept.is_object() && b.settings.kept["bands"]["20m"].contains("before");
    }));
    const json state = b.display.look("state");
    b.ends();
    b.begin();
    CHECK_EQ(b.display.look("sweeps"), all);
    for (const char* name : {"show", "width_hz", "compare", "repeat"})
        CHECK_EQ(b.display.state(name), state[name]);
}

// From an older version, or a backup that somebody has changed.
void odd_things_remembered() {
    for (const json& kept :
         {json(7), json::array(), json{{"bands", 3}, {"show", 4}, {"width_hz", "x"}, {"repeat", nullptr}},
          json{{"bands", {{"20m", 5}, {"40m", {{"last", 1}, {"before", {{"readings", "x"}}}}}}},
               {"show", "nothing"},
               {"width_hz", -5},
               {"compare", ""}}}) {
        Bench b(kept);
        CHECK_EQ(b.display.state("show"), "one_band");
        CHECK_EQ(b.display.state("compare"), "last");
        CHECK_EQ(b.display.state("width_hz"), 0);
        const json all = b.display.look("sweeps");
        for (const auto& [name, band] : all.items())
            CHECK(band["last"].is_null() && band["before"].is_null());
    }
}

void why_not() {
    Bench b;
    const auto cannot = [&b](const std::string& code, const std::string& sentence) {
        CHECK(b.is("cannot_start", code));
        CHECK_EQ(b.display.state("why"), sentence);
        CHECK_EQ(b.display.send("start"), sentence);
    };
    const auto tuned = [&b](int64_t hz) { b.radio.set({{"hz", hz}, {"send_hz", hz}}); };
    b.settings.set({{"transmit.rx_only", true}});
    cannot("rx_only", "RX only is on, so nothing can be sent.");
    CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
    cannot("rx_only", "RX only is on, so nothing can be sent.");
    CHECK_EQ(b.display.change("show", {{"what", "one_band"}}), "");
    b.settings.set({{"transmit.rx_only", false}});
    tuned(9'000'000);
    cannot("not_allowed", "You can't send here. Go to a ham band, or show All bands.");
    CHECK_EQ(b.display.state("band"), "");
    tuned(100'000'000);
    cannot("receive_only", "The radio only receives here. Go to a ham band, or show All bands.");
    b.settings.set({{"transmit.allowed", "anywhere"}});
    cannot("receive_only", "The radio only receives here. Go to a ham band, or show All bands.");
    b.settings.set({{"transverter.1.on", true}});
    tuned(144'300'000);
    cannot("transverter", "A transverter is on here, and it isn't the antenna.");
    b.settings.set({{"transmit.allowed", "ham"}});
    tuned(14'200'000);
    b.radio.set({{"sending", {{"id", nullptr}, {"why", "talk"}}}, {"on_air", true}});
    cannot("transmitting", "Wait until the radio has finished sending.");
    b.radio.set({{"sending", nullptr}, {"on_air", false}});
    CHECK(b.is("cannot_start", ""));
    CHECK_EQ(b.display.state("why"), "");
    b.radio.me.changed("chip", {{"answering", false}});
    cannot("no_readings", "The radio chip isn't answering.");
    CHECK(b.radio.calls.empty());

    // The protected parts are stepped over by themselves. Here there is nothing else.
    b.radio.me.changed("chip", {{"answering", true}});
    tuned(28'207'500);
    CHECK_EQ(b.display.change("width", {{"hz", 20'000}}), "");
    CHECK_EQ(b.display.send("start"), "Nobody may send a test signal here. Tune a little further.");
    CHECK(b.radio.calls.empty());
}

void less_power() {
    Bench b;
    b.settings.set({{"transmit.max_watts", 0.5}});
    b.radio.watts = 0.5;
    b.going();
    CHECK_EQ(b.radio.last("start")["watts"], 0.5);
}

void who_may() {
    Bench b;
    Person web(b.loop, "Web"), mcp(b.loop, "Mcp"), morse(b.loop, "Morse");
    for (Person* p : {&mcp, &morse}) CHECK(p->send("start") != "");
    CHECK(b.display.send("start", {{"user", "ox62-mcp"}}) != "");
    // A page has to be in control, whoever passes it on, and also when that one forgets to say so.
    const std::string control = "Take control of the radio first.";
    CHECK_EQ(web.send("start", {{"name", "Phone"}}), control);
    CHECK_EQ(web.send("start", {{"user", "ox62-display"}}), control);
    CHECK_EQ(b.display.send("start", {{"user", "ox62-web"}, {"name", "Phone"}}), control);
    CHECK_EQ(b.display.send("start", {{"name", "Phone"}}), control);
    b.radio.set({{"control", {{"who", "web"}, {"name", "Laptop"}}}});
    b.rest(30);
    CHECK_EQ(web.send("start", {{"name", "Phone"}}), control);
    CHECK(b.radio.calls.empty());

    b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    b.rest(30);
    CHECK_EQ(web.send("start", {{"user", "ox62-web"}, {"name", "Phone"}}), "");
    CHECK(b.on_air());
    // Radio has to know that it's for a page, as it has rules of its own for those.
    CHECK_EQ(b.radio.last("start")["user"], "ox62-web");
    CHECK_EQ(b.radio.last("start")["name"], "Phone");
    CHECK_EQ(b.radio.last("borrow")["touch"], "end");
    // Anybody may stop it.
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(b.is("sending", false));
    CHECK_EQ(b.display.state("stopped_by"), "you");
    CHECK_EQ(b.display.state("stopped_why"), "");
}
}  // namespace

int main() {
    nothing_before_it_knows();
    a_good_antenna();
    bad_antennas();
    one_that_changes();
    every_band();
    anywhere();
    what_is_chosen();
    odd_things_remembered();
    why_not();
    less_power();
    who_may();
    return checks_failed();
}
