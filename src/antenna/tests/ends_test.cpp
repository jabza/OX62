// What people do that has to end a sweep, in the middle of a signal and between two, and what ends with them.
#include "bench.hpp"

using namespace ox::antenna;
using ox::Bus, ox::json, ox::Loop, ox::wait_for;

namespace {
void stop() {
    Bench b;
    b.going();
    ends(b, [&] { CHECK_EQ(b.display.send("stop"), ""); }, "you", "");
    // A second press does nothing, and the next sweep begins as if nothing had been.
    CHECK_EQ(b.display.send("stop"), "");
    b.sweep();
    CHECK_EQ(b.display.look("sweeps").size(), 1u);
}

// In every step of the beginning: what was asked of Radio before is answered after it.
void stopped_early() {
    for (const int ms : {0, 1, 2, 5, 10, 20, 40, 60, 80, 100}) {
        Bench b;
        CHECK_EQ(b.display.send("start"), "");
        b.rest(ms);
        ends(b, [&] { CHECK_EQ(b.display.send("stop"), ""); }, "you", "");
        CHECK_EQ(b.radio.count("give_back"), b.radio.count("borrow"));
    }
}

// What ends the sweep can come while Radio hasn't answered yet. What it says yes to then has to be undone
// too.
void stopped_before_the_answer() {
    {
        Bench b;
        Person web(b.loop, "Web");
        b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
        b.rest(30);
        b.radio.just_then["borrow"] = [&] { b.radio.set({{"control", {{"who", "radio"}, {"name", ""}}}}); };
        CHECK_EQ(web.send("start", {{"name", "Phone"}}), "");
        ends(b, [] {}, "other", "The web page isn't in control any more, so the radio stopped.");
        CHECK_EQ(b.radio.count("give_back"), 1);
        CHECK_EQ(b.radio.count("start"), 0);
    }
    Bench b;
    b.radio.just_then["start"] = [&] { b.radio.state["hz"] = 14'250'000; };
    CHECK_EQ(b.display.send("start"), "");
    ends(b, [] {}, "other", "Somebody tuned the radio, so the sweep stopped.");
    CHECK_EQ(b.radio.count("start"), 1);
    CHECK_EQ(b.radio.count("stop"), 1);
}

void stopped_between_two() {
    Bench b;
    between_two(b);
    ends(b, [&] { CHECK_EQ(b.display.send("stop"), ""); }, "you", "");
}

void the_screen_is_gone() {
    for (const bool between : {false, true}) {
        Bench b;
        auto other = std::make_unique<Person>(b.loop, "Other");
        if (between) CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
        CHECK_EQ(other->send("start"), "");
        CHECK(b.on_air());
        if (between)
            CHECK(wait_for(b.loop, 5000,
                           [&] { return !b.radio.on_air() && b.radio.state["sending"].is_null(); }));
        ends(b, [&] { other.reset(); }, "other", "The screen that started it is gone, so the radio stopped.");
    }
}

void the_page_loses_control() {
    for (const bool between : {false, true}) {
        for (const json& now :
             {json{{"who", "radio"}, {"name", ""}}, json{{"who", "web"}, {"name", "Laptop"}}}) {
            Bench b;
            Person web(b.loop, "Web");
            b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
            b.rest(30);
            if (between) CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
            CHECK_EQ(web.send("start", {{"name", "Phone"}}), "");
            CHECK(b.on_air());
            if (between)
                CHECK(wait_for(b.loop, 5000,
                               [&] { return !b.radio.on_air() && b.radio.state["sending"].is_null(); }));
            ends(
                b, [&] { b.radio.set({{"control", now}}); }, "other",
                "The web page isn't in control any more, so the radio stopped.");
        }
    }
}

void rx_only_comes_on() {
    for (const bool between : {false, true}) {
        Bench b;
        between ? between_two(b) : b.going();
        ends(
            b, [&] { b.settings.set({{"transmit.rx_only", true}}); }, "other",
            "RX only is on, so nothing can be sent.");
    }
}

void only_ham_bands_again() {
    Bench b;
    b.settings.set({{"transmit.allowed", "anywhere"}});
    b.radio.set({{"hz", 9'000'000}, {"send_hz", 9'000'000}});
    CHECK(b.is("band", "elsewhere"));
    b.going(2);
    b.settings.set({{"transmit.allowed", "ham"}});
    CHECK(b.is("sending", false));
    CHECK(!b.radio.on_air());
    CHECK_EQ(b.display.state("stopped_why"), "The settings for sending changed, so the sweep stopped.");
}

// What comes later in the sweep would go into it.
void a_transverter_comes_on() {
    Bench b;
    between_two(b);
    b.settings.set({{"transmit.watts", 3}});  // this has nothing to do with it
    b.rest(50);
    CHECK_EQ(b.display.state("sending_of"), 11);
    ends(
        b, [&] { b.settings.set({{"transverter.1.on", true}}); }, "other",
        "The settings for sending changed, so the sweep stopped.");
}

// Killed: nobody renews, and Radio notices on D-Bus. Nothing goes on by itself when it's back.
void killed() {
    Bench b;
    b.going();
    b.ends();
    CHECK(wait_for(b.loop, 300, [&] { return !b.radio.on_air(); }));
    b.all_is_back();
    b.begin();
    b.rest(300);
    CHECK_EQ(b.radio.count("start"), 1);
    CHECK_EQ(b.display.state("sending"), false);
}

void somebody_is_at_the_radio() {
    const json talks{{"id", nullptr}, {"why", "talk"}, {"by", "radio"}, {"name", nullptr}};
    {
        Bench b;
        between_two(b);
        b.radio.set({{"sending", talks}, {"on_air", true}});
        CHECK(b.is("sending", false));
        CHECK_EQ(b.display.state("stopped_why"), "Someone is at the radio.");
        CHECK_EQ(b.radio.count("start"), 1);
        CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["borrowed"].is_null(); }));
    }

    // A hand on the radio ends what a page borrowed.
    Bench b;
    b.going();
    ends(
        b,
        [&] {
            b.radio.stop("Someone is at the radio.");
            b.radio.give_back();
        },
        "other", "Someone is at the radio.");
    between_two(b);
    ends(b, [&] { b.radio.give_back(); }, "other", "Someone is at the radio.");
}

// A knob between two bands. It mustn't send where it was turned to.
void somebody_tunes() {
    for (const json& to : {json{{"hz", 3'600'000}}, json{{"mode", "cw"}}, json{{"send_hz", 3'700'000}}})
        for (const bool at_once : {true, false}) {
            if (at_once && to.contains("send_hz")) continue;
            Bench b;
            between_two(b);
            if (!at_once) CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["hz"] == 3'500'500; }));
            b.radio.set(to);
            ends(b, [] {}, "other", "Somebody tuned the radio, so the sweep stopped.");
            CHECK_EQ(b.radio.count("start"), 1);
        }
}
}  // namespace

int main() {
    stop();
    stopped_early();
    stopped_before_the_answer();
    stopped_between_two();
    the_screen_is_gone();
    the_page_loses_control();
    rx_only_comes_on();
    only_ham_bands_again();
    a_transverter_comes_on();
    killed();
    somebody_is_at_the_radio();
    somebody_tunes();
    return checks_failed();
}
