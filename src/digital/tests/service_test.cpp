// The whole service with the made-up mode, a pretend radio and a real PipeWire: who may open what, what it
// asks of the radio, what it hears and sends, and what ends it.
#include <cmath>

#include "digital/digital.hpp"
#include "pretend.hpp"
#include "sound/ears.hpp"
#include "tone.hpp"

using namespace ox::digital;
using ox::Bus, ox::json, ox::Loop, ox::Player, ox::tone, ox::wait_for;

namespace {
struct Bench {
    Loop loop;
    PretendRadio radio{loop};
    PretendSettings settings{loop};
    Person display{loop, "Display"};
    Bus bus{loop};
    double clock_add = 0;
    std::unique_ptr<Digital> digital;

    explicit Bench(const json& kept = nullptr) {
        settings.kept = kept;
        radio.me.start();
        start();
        settings.me.start();
        CHECK(wait_for(loop, 5000, [&] { return there(); }));
    }
    void start() {
        digital = std::make_unique<Digital>(bus, Clock([this] { return Clock().now() + clock_add; }));
        digital->add(tone_part(*digital));
    }
    bool there() {
        ox::Client& c = *display.digital;
        std::optional<bool> ok;
        c.look("state", json::object(), [&](const ox::Answer& a) { ok = a.ok; });
        wait_for(loop, 1000, [&] { return ok.has_value(); });
        return ok.value_or(false);
    }
    bool is(const std::string& part, const json& want, int limit = 4000) {
        return wait_for(loop, limit, [&] { return display.state(part) == want; });
    }
    bool told(const std::string& what, int limit = 8000) {
        return wait_for(loop, limit, [&] {
            const json all = display.look("told");
            return std::find(all.begin(), all.end(), what) != all.end();
        });
    }
    int times(const std::string& what) {
        int n = 0;
        for (const json& t : display.look("told")) n += t == what;
        return n;
    }
    void rest(int ms) { wait_for(loop, ms); }
    // A mode opened by the person at the radio, there and ready.
    void open(const std::string& kind = "") {
        CHECK_EQ(display.listen("open", {{"mode", "tone"}, {"kind", kind}}), "");
        CHECK(is("mode", "tone"));
        CHECK(wait_for(loop, 1000, [&] { return digital->radio().value("mode", "").ends_with("-d"); }));
        rest(30);
    }
};

void nothing_before_it_knows() {
    Loop loop;
    PretendSettings settings(loop);
    Bus bus(loop);
    Digital digital(bus);
    Person display(loop, "Display");
    std::optional<bool> ok;
    display.digital->look("state", json::object(), [&](const ox::Answer& a) { ok = a.ok; });
    CHECK(wait_for(loop, 3000, [&] { return ok.has_value(); }));
    CHECK(!ok.value_or(true));
    settings.me.start();
    CHECK(wait_for(loop, 3000, [&] {
        ok.reset();
        display.digital->look("state", json::object(), [&](const ox::Answer& a) { ok = a.ok; });
        return wait_for(loop, 1000, [&] { return ok.has_value(); }) && *ok;
    }));
    CHECK(display.state("mode").is_null());
    for (const char* action : {"call_cq", "auto", "beacon", "heartbeat", "picture"})
        CHECK_EQ(display.send(action, {{"on", true}, {"every", 5}}),
                 action == std::string("beacon") ? "Open WSPR first." : "Open Digital modes first.");
    // Each list is there, and empty.
    for (const char* list :
         {"rows", "stations", "messages", "aircraft", "aircraft_messages", "warnings", "decoding"})
        CHECK(display.look(list) == json::array());
    for (const char* thing : {"exchange", "contact", "chart", "time_station"})
        CHECK(display.look(thing).is_null());
    CHECK(display.look("text").at("lines").empty());
    CHECK(display.look("pictures").at("pictures").empty());
    CHECK(display.look("spots").at("spots").empty());
    CHECK(display.look("wording").at("messages").empty());
    CHECK(!display.look("ground_stations").empty());  // those are the same everywhere
}

void opened_and_closed() {
    Bench b;
    CHECK_EQ(b.display.listen("open", {{"mode", "smoke"}}), "There is no mode with that name.");
    CHECK_EQ(b.display.listen("open", {{"mode", "tone"}, {"kind", "fast"}}), "Tone has no such kind.");
    CHECK_EQ(b.radio.calls.size(), 0u);
    b.open();
    CHECK_EQ(b.radio.last("borrow")["why"], "digital");
    CHECK_EQ(b.radio.last("borrow")["speaker"], true);
    CHECK_EQ(b.radio.last("borrow")["no_sending"], false);
    CHECK_EQ(b.radio.last("tune"), (json{{"hz", 14'200'000}, {"mode", "usb-d"}}));
    CHECK_EQ(b.radio.last("filter"), (json{{"low_hz", 100}, {"high_hz", 3200}}));
    CHECK_EQ(b.radio.last("receive"),
             (json{{"radio.nr", false}, {"radio.nb", false}, {"radio.notch", false}}));
    CHECK_EQ(b.radio.calls[0].first, "borrow");
    const json s = b.display.look("state");
    CHECK_EQ(s["by"], "person");
    CHECK_EQ(s["band"], "20m");
    CHECK_EQ(s["doing"], "listening");
    CHECK(s["turn_s"].is_null() && s["can_send"].is_null() && s["sending"].is_null());
    CHECK_EQ(s["mark_hz"], 1500.0);

    // Another kind stays where it is, also away from the usual place.
    CHECK_EQ(b.display.listen("tune", {{"hz", 14'205'000}}), "");
    b.open("turns");
    CHECK_EQ(b.display.state("hz"), 14'205'000);
    CHECK_EQ(b.display.state("turn_s"), 3.75);
    CHECK_EQ(b.radio.count("borrow"), 1);

    CHECK_EQ(b.display.listen("close"), "");
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("give_back"); }));
    CHECK(b.display.state("mode").is_null());
    CHECK_EQ(b.display.listen("close"), "");
    CHECK_EQ(b.radio.count("give_back"), 1);

    // It's remembered: the mode, its kind and its band.
    b.radio.set({{"hz", 3'600'000}, {"mode", "lsb"}});
    b.rest(50);
    CHECK_EQ(b.display.listen("open"), "");
    CHECK(b.is("mode", "tone"));
    CHECK_EQ(b.display.state("kind"), "turns");
    CHECK_EQ(b.display.state("hz"), 14'200'000);

    // The screen crashes, so nobody has it open.
    Person web(b.loop, "Web");
    CHECK_EQ(web.listen("open", {{"mode", "tone"}}), "");
    CHECK_EQ(b.display.listen("close"), "");
    {
        Person usb(b.loop, "Usb");
        CHECK_EQ(usb.listen("open", {{"mode", "tone"}}), "");
        CHECK_EQ(web.listen("open", {{"mode", "tone"}}), "");
        CHECK(b.is("mode", "tone"));
    }
    b.rest(100);
    CHECK_EQ(b.display.state("mode"), "tone");  // the web page has it, too
    web.digital.reset();
    CHECK(wait_for(b.loop, 3000, [&] { return b.settings.keeps; }));
    CHECK_EQ(b.settings.kept["mode"], "tone");
}

void gone_with_who_opened_it() {
    Bench b;
    {
        Person usb(b.loop, "Usb");
        CHECK_EQ(usb.listen("open", {{"mode", "tone"}}), "");
        CHECK(b.is("mode", "tone"));
    }
    CHECK(b.is("mode", nullptr));
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("give_back"); }));
}

void bands_marks_and_the_dial() {
    Bench b({{"marks", {{"tone", 9000}}}, {"mode", "gone since"}, {"watts", "much"}, {"bands", 7}});
    b.radio.set({{"hz", 7'050'000}, {"mode", "lsb"}});
    b.open();
    CHECK_EQ(b.radio.state["mode"], "lsb-d");
    CHECK_EQ(b.times("reads LSB-D"), 1);
    CHECK_EQ(b.display.state("mark_hz"), 3190.0);  // the filter's edge, less the width of a signal
    CHECK_EQ(b.display.state("watts"), 5.0);
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
    CHECK(b.is("band", "20m"));
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["mode"] == "usb-d"; }));
    CHECK_EQ(b.times("reads USB-D"), 1);
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");
    CHECK(b.is("band", "40m"));  // round
    CHECK_EQ(b.times("reads USB-D"), 1);
    CHECK_EQ(b.times("reads LSB-D"), 2);
    CHECK_EQ(b.display.listen("band", {{"by", -1}}), "");
    CHECK_EQ(b.display.state("band"), "15m");
    CHECK_EQ(b.display.listen("band", {{"by", 2'000'000'000}}), "");
    CHECK(b.is("band", "40m"));

    CHECK_EQ(b.display.listen("mark", {{"hz", 700}}), "");
    CHECK_EQ(b.display.state("mark_hz"), 700.0);
    CHECK_EQ(b.display.listen("mark", {{"hz", -5}}), "");
    CHECK_EQ(b.display.state("mark_hz"), 100.0);
    CHECK_EQ(b.display.listen("clear_spot"), "No free place was found yet.");
    CHECK_EQ(b.display.send("watts", {{"watts", 0.5}}), "");
    CHECK_EQ(b.display.state("watts"), 0.5);
    b.settings.set({{"transmit.digital_max_watts", 0.2}});
    CHECK(b.is("watts", 0.2));

    // A person turns the dial, and then onto the next band.
    CHECK(wait_for(b.loop, 1000, [&] { return b.digital->radio().value("hz", 0) == 7'100'000; }));
    b.rest(30);
    const int moved = b.times("moved");
    b.radio.set({{"hz", 7'101'000}});
    CHECK(b.is("hz", 7'101'000));
    CHECK_EQ(b.times("moved"), moved + 1);
    b.radio.set({{"hz", 21'000'000}});
    CHECK(b.is("band", "15m"));
    b.rest(200);  // nothing of it is still on its way
    CHECK_EQ(b.times("moved"), moved + 2);
    CHECK_EQ(b.display.listen("tune", {{"hz", -1}}), "The radio can't go there.");
    CHECK_EQ(b.display.listen("band", {{"by", 1}}), "");  // back to the usual place first
    CHECK(b.is("hz", 21'200'000));
}

void the_radio_is_taken() {
    Bench b;
    b.open();
    b.radio.set({{"borrowed", nullptr}});
    CHECK(b.is("mode", nullptr));
    CHECK(wait_for(b.loop, 1000, [&] { return b.display.told.size() == 1; }));
    CHECK_EQ(b.display.told[0], "Somebody took the radio back.");
    b.rest(50);
    CHECK_EQ(b.radio.count("give_back"), 0);  // it isn't ours to give

    b.radio.refuses["borrow"] = "The radio is being updated.";
    b.display.told.clear();
    CHECK_EQ(b.display.listen("open"), "");
    CHECK(wait_for(b.loop, 1000, [&] { return b.display.told.size() == 1; }));
    CHECK_EQ(b.display.told[0], "The radio is being updated.");
    CHECK(b.display.state("mode").is_null());
    CHECK_EQ(b.radio.count("tune"), 1);  // the person's own dial wasn't touched
}

void the_radio_restarts() {
    Loop loop;
    auto radio = std::make_unique<PretendRadio>(loop);
    PretendSettings settings(loop);
    Bus bus(loop);
    Digital digital(bus);
    digital.add(tone_part(digital));
    radio->me.start();
    settings.me.start();
    Person display(loop, "Display");
    wait_for(loop, 200);
    CHECK_EQ(display.listen("open", {{"mode", "tone"}}), "");
    CHECK(wait_for(loop, 1000, [&] { return radio->count("receive"); }));
    radio.reset();
    CHECK(wait_for(loop, 1000, [&] { return display.state("can_send") == "The radio isn't ready yet."; }));
    radio = std::make_unique<PretendRadio>(loop);
    radio->me.start();
    CHECK(wait_for(loop, 2000, [&] { return radio->count("receive"); }));
    CHECK_EQ(radio->count("borrow"), 1);
    CHECK_EQ(radio->last("tune")["hz"], 14'200'000);
    CHECK_EQ(display.state("mode"), "tone");

    // What a person began ends with the radio, and doesn't come back with it.
    CHECK_EQ(display.listen("open", {{"mode", "tone"}, {"kind", "turns"}}), "");
    wait_for(loop, 200);
    CHECK_EQ(display.send("tone", {{"seconds", "1"}, {"repeat", true}}), "");
    radio.reset();
    CHECK(wait_for(loop, 1000, [&] { return display.state("can_send") == "The radio isn't ready yet."; }));
    CHECK_EQ(display.state("doing"), "listening");
    radio = std::make_unique<PretendRadio>(loop);
    radio->me.start();
    wait_for(loop, 4500);  // more than a turn
    CHECK_EQ(radio->count("start"), 0);
}

void whoever_listens() {
    Bench b;
    Person mcp(b.loop, "Mcp"), online(b.loop, "Activity"), system(b.loop, "System");
    b.radio.set({{"hz", 14'100'000}, {"mode", "usb-d"}});
    b.rest(50);
    CHECK_EQ(mcp.listen("open", {{"mode", "tone"}}), "");
    CHECK_EQ(b.display.state("by"), "mcp");
    CHECK_EQ(b.display.state("hz"), 14'100'000);
    b.radio.set({{"hz", 10'100'000}});
    CHECK(b.is("hz", 10'100'000));
    CHECK_EQ(b.radio.calls.size(), 0u);  // MCP borrows and tunes the radio itself
    CHECK_EQ(mcp.listen("tune", {{"hz", 7'100'000}}), "Whoever borrowed the radio tunes it.");
    CHECK_EQ(mcp.listen("band", {{"by", 1}}), "Whoever borrowed the radio tunes it.");
    CHECK_EQ(mcp.listen("mark", {{"hz", 600}}), "");
    CHECK_EQ(b.display.state("can_send"), "Open Digital modes first.");
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}}), "Open Digital modes first.");
    // MCP can't send, or stop somebody who does.
    for (const char* action : {"tone", "stop", "watts"})
        CHECK(!mcp.send(action, {{"seconds", "1"}, {"watts", 1}}).empty());

    // Weather comes before MCP, and a person before both.
    CHECK_EQ(online.listen("open", {{"mode", "tone"}}), "");
    CHECK_EQ(b.display.state("by"), "online");
    CHECK_EQ(mcp.listen("open", {{"mode", "tone"}}), "Something else is using the radio.");
    CHECK_EQ(mcp.listen("close"), "");
    CHECK_EQ(b.display.state("by"), "online");
    b.open();
    CHECK_EQ(b.display.state("by"), "person");
    CHECK_EQ(b.display.state("mark_hz"), 1500.0);  // what MCP chose isn't kept
    CHECK_EQ(b.radio.count("borrow"), 1);
    for (Person* p : {&mcp, &online}) {
        for (const char* action : {"open", "band", "tune", "mark", "clear_spot", "tone_time"})
            CHECK(!p->listen(action, {{"mode", "tone"}, {"by", 1}, {"hz", 7'000'000}}).empty());
        CHECK_EQ(p->listen("close"), "");
    }
    CHECK_EQ(b.display.state("mode"), "tone");
    CHECK_EQ(b.display.state("hz"), 14'200'000);
    CHECK_EQ(system.listen("tone_time", {{"hz", 10'000'000}}), "Digital modes has the radio.");
    CHECK_EQ(b.display.listen("close"), "");

    // System's clock: the frame borrows and tunes, for listening only.
    CHECK_EQ(system.listen("tone_time", {{"hz", 10'000'000}}), "");
    CHECK_EQ(b.display.state("by"), "system");
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("borrow") == 2; }));
    CHECK_EQ(b.radio.last("borrow")["no_sending"], true);
    CHECK_EQ(b.radio.last("borrow")["touch"], "end");
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.state["hz"] == 10'000'000; }));
    CHECK_EQ(system.listen("close"), "");
    CHECK(b.is("mode", nullptr));

    // It always ends, or the clock in Settings would wait for ever.
    CHECK(!mcp.listen("time_station_start").empty());
    CHECK(!b.display.listen("time_station_start").empty());
    CHECK_EQ(system.listen("time_station_start"), "");
    CHECK_EQ(system.look("time_station").at("step"), "listening");
    CHECK_EQ(system.listen("time_station_stop"), "");
    CHECK(system.look("time_station").is_null());
}

void sent() {
    Bench b;
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}}), "Open Digital modes first.");
    b.open();
    CHECK_EQ(b.display.listen("mark", {{"hz", 1000}}), "");
    CHECK_EQ(b.display.send("tone", {{"seconds", "0.8"}}), "");
    CHECK_EQ(b.display.state("doing"), "armed");
    CHECK(b.is("doing", "sending"));
    const json sending = b.display.state("sending");
    CHECK_EQ(sending["text"], "0.8");
    CHECK_EQ(sending["parts"], 1);
    CHECK_EQ(b.radio.last("start")["shift_hz"], 1000 - 1325);
    CHECK_EQ(b.radio.last("start")["user"], "ox62-display");
    CHECK(b.told("sent"));
    CHECK_EQ(b.times("began 0.8"), 1);
    CHECK(b.is("doing", "listening"));
    CHECK_EQ(b.times("stopped"), 0);

    // Below 10 MHz it's LSB-D, where the sound is the other way round.
    CHECK_EQ(b.display.listen("band", {{"by", -1}}), "");
    CHECK(wait_for(b.loop, 1000, [&] { return b.digital->radio().value("mode", "") == "lsb-d"; }));
    b.rest(50);
    CHECK_EQ(b.display.send("tone", {{"seconds", "0.3"}}), "");
    CHECK(wait_for(b.loop, 3000, [&] { return b.radio.count("start") == 2; }));
    CHECK_EQ(b.radio.last("start")["shift_hz"], 325);
    // Another one takes its place.
    CHECK_EQ(b.display.send("tone", {{"seconds", "0.4"}}), "");
    CHECK(b.told("began 0.4"));
    CHECK(wait_for(b.loop, 5000, [&] { return b.times("sent") == 2; }));
    CHECK_EQ(b.display.send("tone", {{"seconds", ""}}), "");
    CHECK(wait_for(b.loop, 1000, [&] { return !b.display.told.empty(); }));
    CHECK_EQ(b.display.told[0], "There is no tone that long.");

    // Longer than a web page may.
    Person web(b.loop, "Web");
    b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    b.rest(50);
    b.display.told.clear();
    CHECK_EQ(web.send("tone", {{"seconds", "176"}, {"name", "Phone"}}), "");
    CHECK(wait_for(b.loop, 3000, [&] { return !b.display.told.empty(); }));
    CHECK(b.display.told[0].find("3 minutes") != std::string::npos);
    Person morse(b.loop, "Morse");  // which forgets to say that it's for a page
    b.display.told.clear();
    CHECK_EQ(morse.send("tone", {{"seconds", "176"}, {"name", "Phone"}}), "");
    CHECK(wait_for(b.loop, 3000, [&] { return !b.display.told.empty(); }));
    CHECK_EQ(b.radio.count("start"), 3);
    CHECK(!b.radio.ran_out);
}

// Opened and pressed at once. Nothing goes out before the radio is where the mode is.
void pressed_at_once() {
    Bench b;
    b.radio.set({{"hz", 7'050'000}, {"mode", "lsb"}});
    b.rest(50);
    std::optional<std::string> said;
    b.display.digital->listen("open", {{"mode", "tone"}, {"kind", ""}});
    b.display.digital->send("tone", {{"seconds", "0.3"}},
                            [&](const ox::Answer& a) { said = a.ok ? "" : a.error; });
    CHECK(wait_for(b.loop, 3000, [&] { return b.radio.count("start") || (said && !said->empty()); }));
    bool tuned = false;
    for (const auto& [action, args] : b.radio.calls) {
        tuned |= action == "tune";
        if (action == "start") CHECK(tuned);
    }
}

void in_turns() {
    Bench b;
    b.open("turns");
    CHECK_EQ(b.display.send("tone", {{"seconds", "1 1.5"}}), "");
    CHECK(b.told("began 1"));
    const Clock clock;
    const double on = clock.at(b.radio.on);
    CHECK(std::abs(on - turn_at(on + 1, 3.75).begins - 0.3) < 0.45);
    CHECK_EQ(b.display.state("sending")["parts"], 2);
    CHECK(b.told("began 1.5"));
    const double next = clock.at(b.radio.on);
    CHECK_EQ(turn_at(next + 1, 3.75).begins, turn_at(on + 1, 3.75).after(1).begins);
    CHECK(b.told("sent"));
    CHECK_EQ(b.times("sent"), 1);

    // Too late for the turn that is on now, so it doesn't go out at all.
    const int starts = b.radio.count("start");
    CHECK(wait_for(b.loop, 5000, [&] {
        const double now = Clock().now(), in = now - turn_at(now, 3.75).begins;
        return in > 1.2 && in < 2;
    }));
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}, {"late", true}}), "");
    CHECK(b.told("late"));
    CHECK_EQ(b.radio.count("start"), starts);

    // Without the time nothing is in its turn.
    b.clock_add = -Clock().now();
    CHECK(!b.display.send("tone", {{"seconds", "1"}}).empty());
    CHECK(b.display.state("notice").get<std::string>().starts_with("The clock isn't set"));
    b.clock_add = 0;
}

// Each of these ends it for good, until a person presses again.
void what_ends_it() {
    Bench b;
    b.open("turns");
    const auto begin = [&] {
        b.radio.calls.clear();
        CHECK_EQ(b.display.send("tone", {{"seconds", "3"}, {"repeat", true}}), "");
        const int before = b.times("began 3");
        CHECK(wait_for(b.loop, 9000, [&] { return b.times("began 3") > before; }));
        b.display.told.clear();
    };
    const auto over = [&](const char* how, int stopped) {
        if (!CHECK(wait_for(b.loop, 1000, [&] { return b.times("stopped") == stopped; })) ||
            !CHECK(wait_for(b.loop, 1000, [&] { return !b.digital->sending(); })))
            std::fprintf(stderr, "after: %s\n", how);
        CHECK(!b.radio.ran_out);
        CHECK(b.display.state("sending").is_null());
    };
    begin();
    CHECK_EQ(b.display.send("stop"), "");
    over("stop", 1);
    CHECK(b.display.told.empty());  // they know

    begin();
    b.radio.set({{"can_send", "RX only is on."}});
    b.radio.stop("RX only is on.");
    over("RX only", 2);
    CHECK_EQ(b.display.told.at(0), "RX only is on.");
    CHECK_EQ(b.display.send("stop"), "");  // never refused
    CHECK_EQ(b.display.send("tone", {{"seconds", "3"}}), "RX only is on.");
    b.radio.set({{"can_send", nullptr}});
    b.rest(50);

    begin();
    b.radio.set({{"mode", "lsb"}});
    over("another mode", 3);
    CHECK_EQ(b.display.told.at(0), "Choose a digital mode first.");
    CHECK_EQ(b.display.send("tone", {{"seconds", "3"}}), "Choose a digital mode first.");
    b.radio.set({{"mode", "usb-d"}});
    b.rest(50);

    begin();
    b.radio.stop("The antenna is bad.");
    over("a bad antenna", 4);
    CHECK_EQ(b.display.told.at(0), "The antenna is bad.");

    begin();
    b.radio.stop("");
    b.radio.set({{"sending", {{"id", nullptr}, {"why", "talk"}, {"by", "mic"}}}, {"on_air", true}});
    over("somebody talks", 5);
    b.radio.set({{"sending", nullptr}, {"on_air", false}});
    b.rest(50);

    begin();
    CHECK_EQ(b.display.listen("open", {{"mode", "tone"}, {"kind", ""}}), "");
    over("another kind", 6);
    b.open("turns");

    // While it waits for its turn, too.
    CHECK_EQ(b.display.send("tone", {{"seconds", "3"}, {"repeat", true}}), "");
    b.radio.set({{"can_send", "The battery is empty."}});
    over("before it began", 7);
    b.radio.set({{"can_send", nullptr}});
    b.rest(50);
    CHECK_EQ(b.display.send("tone", {{"seconds", "3"}, {"repeat", true}}), "");
    b.radio.set({{"sending", {{"id", nullptr}, {"why", "talk"}, {"by", "mic"}}}, {"on_air", true}});
    over("somebody talks before it began", 8);
    b.radio.set({{"sending", nullptr}, {"on_air", false}});
    b.rest(50);

    // Somebody turns the dial while it waits, and it doesn't go out there.
    b.radio.calls.clear();
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}}), "");
    b.radio.set({{"hz", 14'201'000}});
    b.rest(5000);  // more than a turn
    CHECK_EQ(b.radio.count("start"), 0);
    b.radio.set({{"hz", 14'200'000}});
    b.rest(50);

    begin();
    CHECK_EQ(b.display.listen("close"), "");
    CHECK(wait_for(b.loop, 1000, [&] { return b.radio.count("give_back") == 1; }));
    CHECK(b.radio.state["sending"].is_null());
    CHECK_EQ(b.times("stopped"), 9);
}

void what_ends_it_from_outside() {
    Bench b;
    b.open();
    Person web(b.loop, "Web");
    b.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    b.rest(50);
    CHECK_EQ(web.send("tone", {{"seconds", "20"}, {"name", "Tablet"}}), "Take control of the radio first.");
    // A page can't say that it's somebody else, and nobody sends for MCP.
    CHECK_EQ(web.send("tone", {{"seconds", "20"}, {"user", "ox62-display"}}),
             "Take control of the radio first.");
    Person morse(b.loop, "Morse"), mcp(b.loop, "Mcp");
    CHECK_EQ(mcp.send("tone", {{"seconds", "20"}}),
             "MCP can't do this. It's for the person who uses the radio.");
    for (Person* p : {&web, &morse})
        CHECK_EQ(p->send("tone", {{"seconds", "20"}, {"user", "ox62-mcp"}, {"name", "Phone"}}),
                 "MCP can't do this. It's for the person who uses the radio.");
    CHECK_EQ(web.send("tone", {{"seconds", "20"}, {"name", "Phone"}}), "");
    CHECK(b.is("doing", "sending"));
    CHECK_EQ(b.display.state("sending")["name"], "Phone");
    CHECK_EQ(b.radio.last("start")["name"], "Phone");
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}}), "Somebody else is sending.");
    b.radio.set({{"control", {{"who", "radio"}, {"name", nullptr}}}});
    CHECK(wait_for(b.loop, 500, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(b.is("doing", "listening"));

    {
        Person usb(b.loop, "Usb");
        CHECK_EQ(usb.send("tone", {{"seconds", "20"}}), "");
        CHECK(b.is("doing", "sending"));
    }
    CHECK(wait_for(b.loop, 500, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK_EQ(b.display.state("mode"), "tone");  // the person at the radio still reads

    // Another callsign: what goes out would be in the old one's name.
    CHECK_EQ(b.display.send("tone", {{"seconds", "20"}}), "");
    CHECK(b.is("doing", "sending"));
    b.settings.set({{"me.call", ""}});
    CHECK(wait_for(b.loop, 500, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK_EQ(b.display.send("tone", {{"seconds", "1"}}), "Add your callsign first, in Settings, System.");
    b.settings.set({{"me.call", "Q9XYZ"}});
    CHECK(b.is("can_send", nullptr));
    CHECK(!b.radio.ran_out);
}

void nonsense() {
    Bench b;
    b.open();
    const std::vector<json> rubbish = {nullptr,
                                       5,
                                       -1,
                                       1e300,
                                       "",
                                       "x",
                                       std::string(100'000, 'x'),
                                       true,
                                       json::array({1, 2}),
                                       json::object({{"a", 1}})};
    for (const json& r : rubbish) {
        for (const char* action : {"open", "band", "tune", "mark", "clear_spot", "time_station_start"})
            b.display.listen(action, {{"mode", r}, {"kind", r}, {"by", r}, {"hz", r}});
        b.display.listen("open", r);
        for (const char* action : {"watts", "tone", "stop"})
            b.display.send(action, {{"watts", r}, {"seconds", r}, {"user", r}, {"name", r}});
        b.display.ask(ox::Door::look, "places", {{"mode", r}, {"kind", r}});
    }
    b.rest(300);
    CHECK_EQ(b.display.listen("open", {{"mode", "tone"}, {"kind", ""}}), "");
    CHECK_EQ(b.display.state("mode"), "tone");
    CHECK_EQ(b.radio.count("start"), 0);
    const json places = b.display.look("places", {{"mode", "tone"}});
    CHECK_EQ(places["places"].size(), 3u);
    CHECK_EQ(places["places"][0], (json{{"band", "40m"}, {"hz", 7'100'000}, {"mode", "lsb-d"}}));
    CHECK_EQ(places["places"][1]["mode"], "usb-d");
}

// Plays a tone of a second into the receiver. Answers when it began, and what Digital says of it.
std::pair<double, json> play_tone(Bench& b) {
    const Clock clock;
    double began = 0;
    const auto sound = tone(800, 1.0, 12000, 0.3f);
    size_t at = 0;
    const size_t before = b.display.look("tones").size();
    Player player(b.loop, "pretend.receiver", 12000,
                  Player::FillFor([&](std::span<float> room, Steady::time_point when) {
                      if (!at) began = clock.at(when);
                      const size_t n = std::min(room.size(), sound.size() - at);
                      std::copy_n(sound.begin() + static_cast<ptrdiff_t>(at), n, room.begin());
                      at += n;
                      return n;
                  }));
    CHECK(wait_for(b.loop, 8000, [&] { return b.display.look("tones").size() > before; }));
    b.rest(1200);  // the rest of it, if it came in pieces
    const json tones = b.display.look("tones");
    return {began, tones.size() > before ? tones[before] : json{{"time", 0}, {"seconds", 0}, {"hz", 0}}};
}

// A tone at a known moment, and then no sound at all.
void heard() {
    Bench b;
    b.open("turns");
    b.rest(1500);  // PipeWire connects everything
    std::pair<double, json> played{0, {{"seconds", 0}}};
    const auto seconds = [&] { return played.second["seconds"].get<double>(); };
    // A computer with too much to do loses some of the sound, so it's played again until all of it was there.
    // That nothing else is ever left out or put in is in time_test.
    for (int i = 0; i < 5 && std::abs(seconds() - 1) > 0.02; ++i) played = play_tone(b);
    const auto& [began, t] = played;
    std::fprintf(stderr, "heard %.1f ms late, %.3f s, %.1f Hz\n", (t["time"].get<double>() - began) * 1000,
                 seconds(), t["hz"].get<double>());
    CHECK(std::abs(t["time"].get<double>() - began) < 0.05);
    CHECK(std::abs(seconds() - 1) < 0.02);
    CHECK(std::abs(t["hz"].get<double>() - 800) < 5);
    CHECK(b.display.state("notice").is_null());

    ox::private_pipewire("--stop");
    CHECK(b.is("notice", "No sound from the radio.", 8000));
    ox::private_pipewire("--start");
    CHECK(b.is("notice", nullptr, 8000));
}
}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::pair<std::string, void (*)()>> all{
        {"nothing_before_it_knows", nothing_before_it_knows},
        {"opened_and_closed", opened_and_closed},
        {"gone_with_who_opened_it", gone_with_who_opened_it},
        {"bands_marks_and_the_dial", bands_marks_and_the_dial},
        {"the_radio_is_taken", the_radio_is_taken},
        {"the_radio_restarts", the_radio_restarts},
        {"whoever_listens", whoever_listens},
        {"sent", sent},
        {"pressed_at_once", pressed_at_once},
        {"in_turns", in_turns},
        {"what_ends_it", what_ends_it},
        {"what_ends_it_from_outside", what_ends_it_from_outside},
        {"nonsense", nonsense},
        {"heard", heard},
    };
    for (const auto& [name, test] : all) {
        if (argc > 1 && name != argv[1]) continue;
        const auto began = Steady::now();
        const int before = check_failures;
        test();
        std::fprintf(stderr, "%s %s, %.1f s\n", check_failures == before ? "ok  " : "BAD ", name.c_str(),
                     std::chrono::duration<double>(Steady::now() - began).count());
    }
    return checks_failed();
}
