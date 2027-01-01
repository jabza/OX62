// What goes wrong at the radio or its antenna, and ends a sweep too.
#include "bench.hpp"

using namespace ox::antenna;
using ox::Bus, ox::json, ox::Loop, ox::wait_for;

namespace {
// Nothing is sent before the radio says that it's where it was told to go, and nothing is read there either.
void the_radio_doesnt_move() {
    Bench b;
    b.radio.moves = false;
    CHECK_EQ(b.display.send("start"), "");
    b.rest(500);
    CHECK_EQ(b.radio.count("start"), 0);
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(b.is("sending", false));
    b.radio.moves = true;
    b.going();
    ends(b, [&] { b.radio.moves = false; }, "other", "The radio didn't move on.", 2500);
}

// What Radio ends by itself comes with its own sentence, and nothing tries again.
void the_radio_ends_it() {
    Bench b;
    b.going();
    ends(b, [&] { b.radio.stop("The radio is too hot to send."); }, "other", "The radio is too hot to send.");
    between_two(b);
    b.radio.refuses["start"] = "The radio is hot. Let it rest.";
    ends(b, [] {}, "other", "The radio is hot. Let it rest.");
}

void radio_goes_away() {
    Loop loop;
    PretendSettings settings(loop);
    auto radio = std::make_unique<PretendRadio>(loop);
    radio->begin();
    settings.begin();
    Bus bus(loop);
    Antenna antenna(bus, Bench::pace);
    Person display(loop, "Display");
    std::optional<bool> begun;
    CHECK(wait_for(loop, 5000, [&] {
        begun.reset();
        display.antenna.send("start", json::object(), [&](const ox::Answer& a) { begun = a.ok; });
        return wait_for(loop, 1000, [&] { return begun.has_value(); }) && *begun;
    }));
    CHECK(wait_for(loop, 3000, [&] { return radio->on_air(); }));
    radio.reset();
    CHECK(wait_for(loop, 3000, [&] { return display.state("sending") == false; }));
    CHECK_EQ(display.state("stopped_why"), "The radio stopped answering.");
    CHECK_EQ(display.state("cannot_start"), "no_readings");
    // Another one comes, and nobody has pressed anything.
    radio = std::make_unique<PretendRadio>(loop);
    radio->begin();
    CHECK(wait_for(loop, 3000, [&] { return display.state("cannot_start") == ""; }));
    wait_for(loop, 300);
    CHECK(radio->calls.empty());
    CHECK_EQ(display.send("start"), "");
    CHECK(wait_for(loop, 3000, [&] { return radio->on_air(); }));
}

// Each thing that is asked of Radio can be refused.
void refused() {
    for (const char* action : {"borrow", "receive", "tune", "start"}) {
        Bench b;
        b.radio.refuses[action] = "No, not now.";
        CHECK_EQ(b.display.send("start"), "");
        ends(b, [] {}, "other", "No, not now.");
        CHECK(b.radio.places.empty());
        CHECK_EQ(b.radio.count("give_back"),
                 b.radio.count("borrow") && action != std::string("borrow") ? 1 : 0);
    }
    // In the middle, while it's on the air.
    Bench b;
    b.going();
    ends(b, [&] { b.radio.refuses["tune"] = "No, not now."; }, "other", "No, not now.");
}

void no_signal() {
    Bench b;
    b.radio.antenna = [](int64_t hz) { return hz > 14'030'000 ? 0.0 : 1.2; };
    CHECK_EQ(b.display.send("start"), "");
    ends(b, [] {}, "no_power", "Stopped: no signal went out at 14.036 MHz.", 3000);
    CHECK_EQ(b.display.state("stopped_hz"), b.radio.measured.back());
}

void no_meter() {
    Bench b;
    b.going();
    ends(
        b, [&] { b.radio.measures = false; }, "no_readings", "Stopped: the radio chip isn't answering.",
        1000);
    b.radio.measures = true;
    b.going();
    ends(
        b,
        [&] {
            b.radio.me.changed("chip", {{"answering", false}});
            b.rest(30);
            b.radio.stop("The radio chip isn't answering.");
        },
        "no_readings", "Stopped: the radio chip isn't answering.");
}

// One watt can't hurt the transmitter, whatever is connected. What the chip sends may be more than it was
// told.
void a_bad_match_with_power() {
    const std::string why = "The antenna doesn't match, so the radio stopped. Is it connected?";
    for (const bool all_bands : {false, true}) {
        Bench b;
        if (all_bands) CHECK_EQ(b.display.change("show", {{"what", "all_bands"}}), "");
        b.radio.antenna = always(9);
        b.going();
        ends(b, [&] { b.radio.watts = 5; }, "other", why);
    }
    // A good one takes it, and a bad one takes one watt, or a short pulse.
    Bench b;
    b.radio.watts = 5;
    b.sweep();
    b.radio.antenna = always(9);
    b.radio.watts = 1.5;
    b.sweep();
}

// Nobody can hear from across the garden that the antenna isn't connected.
void repeating_without_a_match() {
    Bench b;
    b.radio.antenna = always(25.5);
    CHECK_EQ(b.display.change("width", {{"hz", 20'000}}), "");
    CHECK_EQ(b.display.change("repeat", {{"on", true}}), "");
    CHECK_EQ(b.display.send("start"), "");
    CHECK(b.is("sending", false, 30000));
    CHECK_EQ(b.display.state("stopped_why"),
             "Stopped: no match anywhere in three sweeps. Check the antenna and the cable.");
    CHECK_EQ(b.radio.count("start"), 3);
    b.all_is_back();
    CHECK_EQ(b.last("20m")["advice"], "no_match");
}

// The chip isn't ready for another band at once after it has sent.
void it_waits_until_it_may() {
    Bench b;
    b.radio.set({{"can_send", "The radio is getting ready to send. Try again in a few seconds."}});
    CHECK_EQ(b.display.send("start"), "");
    b.rest(500);
    CHECK_EQ(b.radio.count("start"), 0);
    b.radio.set({{"can_send", nullptr}});
    CHECK(b.on_air());
    CHECK_EQ(b.display.send("stop"), "");
    CHECK(b.is("sending", false));

    b.radio.set({{"can_send", "The battery is too cold."}});
    b.rest(50);
    CHECK_EQ(b.display.send("start"), "");
    CHECK(b.is("sending", false, 12000));
    CHECK_EQ(b.display.state("stopped_why"), "The battery is too cold.");
    CHECK_EQ(b.radio.places.size(), 1u);
    b.all_is_back();
}
}  // namespace

int main() {
    the_radio_doesnt_move();
    the_radio_ends_it();
    radio_goes_away();
    refused();
    no_signal();
    no_meter();
    a_bad_match_with_power();
    repeating_without_a_match();
    it_waits_until_it_may();
    return checks_failed();
}
