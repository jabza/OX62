// The messages, from the microphone to the air.
#include <filesystem>

#include "common/paths.hpp"
#include "table.hpp"

using namespace ox;

// A voice message goes out from its first to its last sample, with the transmitter on all that time.
static void message_is_played_whole(Table& t) {
    CHECK_EQ(t.sound.ask(Door::send, "message_send", {{"n", 1}}).error,
             "This message is empty. Hold to record it.");
    CHECK_EQ(t.radio.starts, 0);
    t.record_voice(1000, 1.5);
    const double seconds = t.message(1)["seconds"];
    CHECK(seconds > 1.45 && seconds < 1.75);
    CHECK(t.message(1)["recorded"].get<int64_t>() > 1700000000);

    t.off = 0;
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}, {"name", "Phone"}}).ok);
    CHECK(t.wait(5000, [&] { return t.off; }));
    const size_t on = t.on, off = t.off;
    CHECK(t.idle());
    t.wait(300);
    const auto card = t.card.heard();
    CHECK(silent(between(card, on > 9600 ? on - 9600 : 0, on)));
    CHECK(silent(between(card, off, card.size())));
    const Loud loud = loud_part(between(card, on, off), 0.1f);
    CHECK(std::abs(static_cast<double>(loud.length()) / ears_rate - 1.5) < 0.05);
    // Time for the transmitter before the first word, and it isn't kept on for long after the last.
    CHECK(loud.from > 0.09 * ears_rate);
    CHECK(off - on - loud.to < 0.5 * ears_rate);
    CHECK(level_of(between(card, on + loud.from + 4800, on + loud.from + 62400), 1000) > 0.7f);
    CHECK_EQ(t.radio.last_start["why"], "message");
    CHECK_EQ(t.radio.last_start["sound"], "linux");
    CHECK_EQ(t.radio.last_start["name"], "Phone");
    CHECK_EQ(t.radio.last_start["at_most_s"], 7);
}

static void second_press_stops(Table& t) {
    t.off = 0;
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
    t.wait(500);
    CHECK_EQ(t.state()["message"]["state"], "sending");
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(200, [&] { return t.off; }));
    t.wait(400);
    CHECK(silent(between(t.card.heard(), t.off + ears_rate / 10, SIZE_MAX)));
    CHECK(t.state()["message"].is_null());

    // Before Radio has even said which one it is.
    Client impatient(t.screen, "Sound");
    const int stops = t.radio.stops;
    for (const char* action : {"message_send", "message_stop"}) impatient.send(action, {{"n", 1}});
    CHECK(t.wait(1000, [&] { return t.radio.stops == stops + 1; }));
    CHECK(!t.wait(1000, [&] { return !t.radio.state["sending"].is_null(); }));
}

// Another one takes its place, and also waits until the transmitter is on again.
static void another_message(Table& t) {
    t.record_voice(700, 1, 3);
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
    t.wait(500);
    const int starts = t.radio.starts;
    t.off = 0;
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 3}}).ok);
    CHECK(t.wait(200, [&] { return t.off; }));
    const size_t off = t.off;
    CHECK(t.wait(3000, [&] { return t.radio.starts > starts; }));
    const size_t on = t.on;
    t.off = 0;
    CHECK(t.wait(5000, [&] { return t.off; }));
    CHECK(t.idle());
    const auto card = t.card.heard();
    CHECK(silent(between(card, off + ears_rate / 20, on)));
    const Loud loud = loud_part(between(card, on, t.off), 0.1f);
    CHECK(std::abs(static_cast<double>(loud.length()) / ears_rate - 1) < 0.05);
    CHECK(level_of(between(card, on + loud.from + 4800, on + loud.from + 38400), 700) > 0.7f);
}

// Radio ends it, for whatever reason of its own: then Sound is silent too, and doesn't start again. Whoever
// pressed is told why, unless it was a person who ended it.
static void radio_stops(Table& t) {
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 3}});
    const std::string dropped = "The connection dropped, so the radio stopped.";
    for (const std::string why : {"", dropped.c_str()}) {
        t.display.told.clear();
        const int starts = t.radio.starts;
        CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
        CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
        t.wait(500);
        t.radio.stop_sending(why);
        const size_t off = t.card.count();
        t.wait(why.empty() ? 3800 : 500);
        CHECK_EQ(t.radio.starts, starts + 1);
        CHECK(t.state()["message"].is_null());
        CHECK(silent(between(t.card.heard(), off + ears_rate / 10, SIZE_MAX)));
        CHECK(t.display.told == (why.empty() ? std::vector<std::string>{} : std::vector<std::string>{why}));
    }

    // Before the transmitter was ever on, as when the speaker's wire isn't free in time.
    for (const bool morse : {false, true}) {
        t.display.told.clear();
        t.radio.set({{"mode", morse ? "cw" : "usb"}});
        t.wait(100);
        const std::string busy = "The speaker was still busy, so nothing was sent. Try again.";
        CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
        CHECK(t.wait(1000, [&] { return !t.radio.state["sending"].is_null(); }));
        t.radio.stop_sending(busy);
        CHECK(t.wait(1000, [&] { return !t.display.told.empty(); }));
        CHECK(t.display.told == std::vector<std::string>{busy});
        CHECK(t.state()["message"].is_null());
    }

    // What the web page sent is told there, and by Display.
    t.display.told.clear();
    t.radio.set({{"mode", "usb"}, {"control", {{"who", "web"}, {"name", "Phone"}}}});
    t.wait(100);
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}, {"user", "ox62-web"}, {"name", "Phone"}}).ok);
    CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
    t.radio.stop_sending("Someone is at the radio.");
    CHECK(t.idle());
    t.wait(300);
    CHECK(t.display.told.empty());
    t.radio.set({{"control", {{"who", "radio"}, {"name", ""}}}});
}

static void repeats_until_touched(Table& t) {
    int starts = t.radio.starts, stops = t.radio.stops;
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(5000, [&] { return t.radio.stops == stops + 1; }));
    CHECK(t.wait(500, [&] { return t.state()["message"]["state"] == "waiting"; }));
    CHECK(!t.wait(2500, [&] { return t.radio.starts > starts + 1; }));
    CHECK(t.wait(5000, [&] { return t.radio.stops == stops + 2; }));
    CHECK(t.wait(500, [&] { return t.state()["message"]["state"] == "waiting"; }));
    t.radio.set({{"hz", 14206000}});
    CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));
    CHECK(!t.wait(3500, [&] { return t.radio.starts > starts + 2; }));

    // Nothing may be sent for a moment while it waits.
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(5000, [&] { return t.state()["message"]["state"] == "waiting"; }));
    t.radio.set({{"can_send", "The battery is empty."}});
    CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));
    t.radio.set({{"can_send", nullptr}});
    starts = t.radio.starts - 2, stops = t.radio.stops - 2;

    // Someone else sends while it waits.
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(5000, [&] { return t.radio.stops == stops + 3; }));
    CHECK(t.wait(500, [&] { return t.state()["message"]["state"] == "waiting"; }));
    t.radio.start({{"why", "talk"}}, {});
    CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));
    t.radio.stop_sending();
    CHECK(!t.wait(3500, [&] { return t.radio.starts > starts + 4; }));
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", false}});
}

// Every reason not to send comes back as a sentence, and nothing reaches Radio.
static void refusals(Table& t) {
    const int starts = t.radio.starts;
    const auto no = [&](const json& args) { return t.sound.ask(Door::send, "message_send", args).error; };
    CHECK_EQ(no({{"n", 2}}), "This message is empty. Hold to record it.");
    CHECK(no({{"n", 6}}) != "");
    CHECK(no({}) != "");
    CHECK(no({{"n", "1"}}) != "");
    t.radio.set({{"mode", "usb-d"}});
    CHECK(t.wait(1000, [&] { return no({{"n", 1}}) == "Messages work in voice modes and Morse."; }));
    t.radio.set({{"mode", "usb"}, {"can_send", "RX only is on, so nothing can be sent."}});
    CHECK(t.wait(1000, [&] { return no({{"n", 1}}) == "RX only is on, so nothing can be sent."; }));
    t.radio.set({{"can_send", nullptr}});
    CHECK_EQ(t.radio.starts, starts);
    CHECK(t.state()["message"].is_null());
}

static void morse(Table& t) {
    t.radio.set({{"mode", "cw"}});
    const size_t before = t.card.count();
    CHECK(t.wait(1000, [&] { return t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok; }));
    CHECK(t.wait(1000, [&] { return t.state()["message"]["left_s"] > 1; }));
    CHECK_EQ(t.radio.last_morse["text"], "CQ CQ DE N0CALL/P N0CALL/P K");
    // Radio keys it, and goes on for as long as Sound says that it's still there.
    CHECK(!t.wait(2500, [&] { return t.radio.state["sending"].is_null(); }));
    t.radio.stop_sending();
    CHECK(t.idle());

    CHECK_EQ(t.sound.ask(Door::send, "message_send", {{"n", 2}}).error, "Their callsign is missing.");
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 2}, {"his", "m0abc"}}).ok);
    CHECK(t.wait(1000, [&] { return t.radio.last_morse["text"] == "M0ABC DE N0CALL/P N0CALL/P K"; }));
    CHECK(t.sound.ask(Door::send, "message_stop").ok);
    CHECK(t.idle());

    CHECK_EQ(t.sound.ask(Door::send, "message_send", {{"n", 5}}).error,
             "This message is empty. Hold to type it.");

    // It only repeats when all of it went out.
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 3}});
    for (const std::string why : {"RX only was switched on.", ""}) {
        CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
        CHECK(t.wait(1000, [&] { return !t.radio.state["sending"].is_null(); }));
        t.wait(500);
        t.radio.stop_sending(why);
        t.wait(200);
        CHECK_EQ(t.state()["message"].is_null(), !why.empty());
    }
    t.sound.ask(Door::send, "message_stop");
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", false}});
    CHECK(silent(between(t.card.heard(), before, SIZE_MAX)));

    t.settings.set({{"me.call", ""}});
    CHECK(t.wait(1000, [&] {
        return t.sound.ask(Door::send, "message_send", {{"n", 1}}).error ==
               "Add your callsign first, in Settings, System.";
    }));
    t.settings.set({{"me.call", "N0CALL"}});
    t.radio.set({{"mode", "usb"}});
    CHECK(t.idle());
}

// Radio is told who really asks, and what the web page started ends when it isn't in control any more.
static void from_the_web_page(Table& t) {
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 3}});
    t.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    auto web_bus = std::make_unique<Bus>(t.loop);
    auto web = std::make_unique<Service>(*web_bus, "Web");
    web->start();
    auto client = std::make_unique<Client>(*web_bus, "Sound");
    t.wait(100);
    const auto send = [&] {
        client->send("message_send", {{"n", 1}, {"name", "Phone"}});
        CHECK(t.wait(5000, [&] { return t.state()["message"]["state"] == "waiting"; }));
        CHECK_EQ(t.radio.last_start["user"], "ox62-web");
    };
    send();
    t.radio.set({{"control", {{"who", "radio"}, {"name", ""}}}});
    CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));

    // Its program ends.
    t.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    client->send("message_send", {{"n", 1}, {"name", "Phone"}});
    CHECK(t.wait(3000, [&] { return !t.radio.state["sending"].is_null(); }));
    client.reset(), web.reset(), web_bus.reset();
    CHECK(t.wait(500, [&] { return t.radio.state["sending"].is_null(); }));
    t.radio.set({{"control", {{"who", "radio"}, {"name", ""}}}});
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", false}});
    CHECK(t.idle());
}

// Display passes on what is pressed on the web page, and says so. The same rules count then.
static void passed_on_for_the_web_page(Table& t) {
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 3}});
    t.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    t.wait(100);
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}, {"user", "ox62-web"}, {"name", "Phone"}}).ok);
    CHECK(t.wait(5000, [&] { return t.state()["message"]["state"] == "waiting"; }));
    CHECK_EQ(t.radio.last_start["user"], "ox62-web");
    CHECK_EQ(t.radio.last_start["name"], "Phone");
    t.radio.set({{"control", {{"who", "radio"}, {"name", ""}}}});
    CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));
    // The next one would be more than 3 minutes after the press. At the radio it waits for that.
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 190}});
    for (const bool page : {true, false}) {
        t.radio.set({{"control", {{"who", page ? "web" : "radio"}, {"name", page ? "Phone" : ""}}}});
        t.wait(100);
        const json args = page ? json{{"n", 1}, {"user", "ox62-web"}, {"name", "Phone"}} : json{{"n", 1}};
        const int stops = t.radio.stops;
        CHECK(t.sound.ask(Door::send, "message_send", args).ok);
        CHECK(t.wait(5000, [&] { return t.radio.stops == stops + 1; }));
        t.wait(300);
        CHECK_EQ(t.state()["message"].is_null(), page);
    }
    t.sound.ask(Door::send, "message_stop");
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", false}});
    CHECK(t.idle());
    CHECK(t.wait(1000, [&] { return t.radio.state["on_air"] == false; }));
}

// PipeWire is gone in the middle of a message, so nothing comes out of it any more. Then the transmitter
// isn't kept on for the rest of it.
static void the_sound_stands_still(Table& t) {
    t.display.told.clear();
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
    t.wait(500);
    private_pipewire("--stop");
    CHECK(t.wait(4000, [&] { return t.radio.state["sending"].is_null(); }));
    CHECK(t.idle());
    t.wait(100);
    CHECK(t.display.told == std::vector<std::string>{"The sound stopped, so the message did too."});
    private_pipewire("--start");
}

static void killed_in_a_message(Table& t) {
    t.off = 0;
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    CHECK(t.wait(3000, [&] { return t.radio.state["on_air"] == true; }));
    t.wait(500);
    CHECK(!silent(between(t.card.heard(), t.card.count() - 4800, SIZE_MAX)));
    const int starts = t.radio.starts;
    t.sound.kill();
    CHECK(t.wait(300, [&] { return t.off; }));
    t.wait(400);
    CHECK(silent(between(t.card.heard(), t.off + ears_rate / 10, SIZE_MAX)));
    t.sound.start();
    // It never begins again by itself.
    CHECK(!t.wait(1000, [&] { return t.radio.starts > starts; }));
    CHECK(t.state()["message"].is_null());
}

// The receiver is still heard for a moment after the microphone was asked for. That isn't kept, and doesn't
// count as somebody who talks.
static void nothing_of_the_receiver(Table& t) {
    const json before = t.message(1);
    t.display.told.clear();
    {
        auto receiver = std::make_unique<Player>(t.loop, "pretend.receiver", 48000,
                                                 Player::all_of(tone(900, 10, 48000, 0.1f)), [] {});
        t.wait(1000);
        t.radio.on_mic = [&] { receiver.reset(); };
        t.radio.chip_takes_ms = 200;
        CHECK(t.sound.ask(Door::change, "message_record", {{"n", 1}}).ok);
        CHECK_EQ(t.state()["message"]["state"], "starting");
        CHECK(t.wait(2000, [&] { return !receiver; }));
        t.radio.on_mic = {};
        t.radio.chip_takes_ms = 40;
    }
    CHECK(t.wait(5000, [&] { return !t.display.told.empty(); }));
    CHECK(t.display.told == std::vector<std::string>{"Nothing heard. Recording needs the hand microphone."});
    CHECK(t.message(1) == before);
    CHECK(t.sound.ask(Door::change, "message_record_stop", {{"keep", false}}).ok);
    CHECK(t.idle());
}

// Whoever begins to talk as soon as the radio shows that it records has the first word too.
static void the_first_word_is_kept(Table& t) {
    const json before = t.message(4);
    for (int i = 0; i < 3; ++i) {
        CHECK(t.sound.ask(Door::change, "message_record", {{"n", 4}}).ok);
        CHECK(t.wait(2000, [&] { return t.state()["message"]["state"] == "recording"; }));
        bool done = false;
        Player voice(t.loop, "pretend.receiver", 48000, Player::all_of(tone(700, 1, 48000, 0.1f)),
                     [&] { done = true; });
        CHECK(t.wait(4000, [&] { return done; }));
        t.wait(200);
        CHECK(t.sound.ask(Door::change, "message_record_stop", {{"keep", true}}).ok);
        CHECK(t.wait(2000, [&] { return t.radio.state["speaker"] == "receiver"; }));
        const double seconds = t.message(4)["seconds"];
        if (!CHECK(seconds > 0.97)) std::fprintf(stderr, "^ of 1 s, %.2f s are left\n", seconds);
        t.wait(200);
    }
    t.sound.ask(Door::change, "message_clear", {{"n", 4}});
    CHECK(t.message(4) == before);
}

// A Radio that never gets the microphone to come in.
static void the_microphone_never_comes(Table& t) {
    t.display.told.clear();
    t.radio.chip_takes_ms = 60'000;
    CHECK(t.sound.ask(Door::change, "message_record", {{"n", 1}}).ok);
    CHECK(t.wait(5000, [&] { return !t.display.told.empty(); }));
    CHECK(t.display.told == std::vector<std::string>{"The microphone can't be used right now."});
    CHECK(t.state()["message"].is_null());
    t.radio.chip_takes_ms = 40;
    CHECK(t.idle());
}

// What the microphone gives isn't kept when it's nothing, or when the person sends instead.
static void nothing_to_keep(Table& t) {
    const json before = t.message(1);
    t.display.told.clear();
    CHECK(t.sound.ask(Door::change, "message_record", {{"n", 1}}).ok);
    CHECK(t.wait(5000, [&] { return !t.display.told.empty(); }));
    CHECK_EQ(t.display.told[0], "Nothing heard. Recording needs the hand microphone.");
    CHECK(t.sound.ask(Door::change, "message_record", {{"n", 1}}).ok);
    CHECK(t.wait(2000, [&] { return t.radio.state["speaker"] == "mic"; }));
    t.radio.start({{"why", "talk"}}, {});
    CHECK(t.wait(1000, [&] { return t.display.told.size() == 2; }));
    CHECK(t.wait(1000, [&] { return !t.radio.state["sending"].is_null(); }));
    t.radio.stop_sending();
    CHECK(t.message(1) == before);
    CHECK(t.idle());
}

// Another page takes control while it waits. What the first one armed is over, and doesn't come back with it.
static void another_page_takes_control(Table& t) {
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", true}, {"wait_s", 3}});
    const auto control = [&](const char* who, const char* name) {
        t.radio.set({{"control", {{"who", who}, {"name", name}}}});
        t.wait(100);
    };
    // Also when whoever passes it on forgets to say that it's from a page: only a page has a name.
    for (const json& from :
         {json{{"n", 1}, {"user", "ox62-web"}, {"name", "Phone"}}, json{{"n", 1}, {"name", "Phone"}}}) {
        control("web", "Phone");
        CHECK(t.sound.ask(Door::send, "message_send", from).ok);
        CHECK(t.wait(5000, [&] { return t.state()["message"]["state"] == "waiting"; }));
        const int starts = t.radio.starts;
        control("web", "Tablet");
        CHECK(t.wait(500, [&] { return t.state()["message"].is_null(); }));
        control("web", "Phone");
        CHECK(!t.wait(3500, [&] { return t.radio.starts > starts; }));
        t.sound.ask(Door::send, "message_stop");
        CHECK(t.idle());
    }
    control("radio", "");
    t.sound.ask(Door::change, "message_change", {{"n", 1}, {"repeat", false}});
    CHECK(t.idle());
}

// It was pressed for another frequency than the one the radio is on when it could begin at last.
static void pressed_for_another_frequency(Table& t) {
    const int starts = t.radio.starts;
    t.radio.start({{"why", "talk"}}, {});
    t.wait(100);
    CHECK(t.sound.ask(Door::send, "message_send", {{"n", 1}}).ok);
    t.wait(200);
    t.radio.set({{"hz", 14'290'000}});
    t.wait(200);
    t.radio.stop_sending();
    CHECK(!t.wait(1500, [&] { return t.radio.starts > starts + 1; }));
    CHECK(t.state()["message"].is_null());
    t.sound.ask(Door::send, "message_stop");
    CHECK(t.idle());
}

static void mcp_asks(Table& t) {
    const int starts = t.radio.starts;
    CHECK(!t.sound.ask(Door::send, "message_send", {{"n", 1}, {"user", "ox62-mcp"}}).ok);
    // By itself, as if D-Bus had let it through.
    Bus its_own(t.loop);
    Service mcp(its_own, "Mcp");
    mcp.start();
    std::optional<Answer> answer;
    Client sound(its_own, "Sound");
    sound.send("message_send", {{"n", 1}}, [&](const Answer& a) { answer = a; });
    CHECK(t.wait(2000, [&] { return answer.has_value(); }));
    CHECK(answer && answer->error == "MCP can't do this. It's for the person who uses the radio.");
    CHECK(!t.wait(1000, [&] { return t.radio.starts > starts; }));
    t.sound.ask(Door::send, "message_stop");
    CHECK(t.idle());
}

int main() {
    std::filesystem::create_directories(paths::run(""));
    Table t;
    message_is_played_whole(t);
    second_press_stops(t);
    another_message(t);
    radio_stops(t);
    repeats_until_touched(t);
    refusals(t);
    morse(t);
    from_the_web_page(t);
    passed_on_for_the_web_page(t);
    another_page_takes_control(t);
    pressed_for_another_frequency(t);
    mcp_asks(t);
    killed_in_a_message(t);
    nothing_of_the_receiver(t);
    the_first_word_is_kept(t);
    the_microphone_never_comes(t);
    nothing_to_keep(t);
    the_sound_stands_still(t);  // the last, because the rest listens to that PipeWire
    return checks_failed();
}
