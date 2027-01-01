// The real program, between a chip that writes down what it is told and programs that ask it things. Each
// rule about sending has a test here or in rules_test that fails without it.
#include <algorithm>

#include "service_bench.hpp"

using namespace ox;
using namespace ox::testing;

namespace {
// ---- What may be sent at all

void rx_only() {
    Bench b({{"transmit.rx_only", true}, {"transmit.vox", true}});
    CHECK(!b.display.may());
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    for (const char* sound : {"mic", "linux"}) CHECK(!b.display.start("talk", sound));
    CHECK(!b.display.send("tune_atu").ok);
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(!b.display.send("morse", {{"text", "E"}}).ok);
    b.set({{"transmit.allowed", "anywhere"}});
    rest(300ms);
    CHECK(!b.display.start("talk", "mic"));
    CHECK_EQ(b.watts(), 0.0);
    CHECK_EQ(b.chip.word(22) >> 26 & 1, 0u);  // VOX
    CHECK(b.chip.word(33) >> 29 & 1);         // the trainer
    CHECK(b.chip.table() == chip::BandTable{});
    CHECK(!b.ever_pressed());

    // It ends what is being sent, too.
    b.set({{"transmit.rx_only", false}});
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    CHECK(b.chip.table().open);  // it says yes only when the chip does too
    CHECK(b.display.listen("tune", {{"hz", 14'200'000}}));
    const uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    b.set({{"transmit.rx_only", true}});
    CHECK(until([&] { return b.quiet(); }, 300ms));
    CHECK(!b.display.send("hold", {{"id", id}}).ok);
}

// Settings has a fault, so nobody knows whether RX only is on.
void without_settings() {
    Bench b(json::object(), false);
    CHECK(until([&] { return b.chip.word(1) != 0; }));  // it does receive
    CHECK(!b.display.may());
    CHECK(!b.display.start("talk", "mic"));
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    CHECK_EQ(b.watts(), 0.0);
    CHECK(!b.ever_pressed());
}

void only_where_it_may() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 9'650'000}}));
    CHECK(!b.display.start("talk", "mic"));
    CHECK(until([&] { return b.chip.word(1) == 9'650'000 && b.watts() == 0; }, 500ms));
    b.set({{"transmit.allowed", "anywhere"}});
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    CHECK(b.chip.table().open);
    CHECK(b.display.start("talk", "mic") && until([&] { return b.pressed() == mic; }));
    // Whoever sends can't move it to where nothing may be sent, and nobody else can move it at all.
    CHECK(!b.display.listen("tune", {{"hz", 98'000'000}}));
    CHECK_EQ(b.display.state("hz"), 9'650'000);
    App other("Digital");
    CHECK(!other.listen("tune", {{"hz", 9'660'000}}));
    CHECK(!other.listen("vfo", {{"use", "B"}}));
    CHECK(b.display.listen("tune", {{"hz", 9'660'000}}));
    CHECK(until([&] { return b.chip.word(1) == 9'660'000; }, 500ms));
    CHECK_EQ(b.pressed(), mic);
}

// ---- Who may

void who_may() {
    Bench b;
    for (const char* name : {"Mcp", "Scanner", "Stations"}) {
        App a(name);
        CHECK(!a.start("talk", "linux"));
        CHECK(!a.start("talk", "mic"));
        CHECK(!a.send("morse", {{"text", "E"}}).ok);
        CHECK(!a.send("tune_atu").ok);
    }
    // The radio's own microphone is for whoever is at the radio.
    for (const char* name : {"Digital", "Sound", "Antenna", "Morse"}) {
        App a(name);
        CHECK(!a.start("talk", "mic"));
    }
    CHECK(!b.ever_pressed());
    // And nobody passes on what MCP wants.
    const json for_mcp{{"why", "message"}, {"sound", "linux"}, {"user", "ox62-mcp"}};
    for (const char* name : {"Sound", "Digital", "Antenna"}) CHECK(!App(name).start(for_mcp));
    CHECK(!b.display.start(for_mcp));
    CHECK(!b.display.send("tune_atu", {{"user", "ox62-mcp"}}).ok);
    CHECK(!b.ever_pressed());
    App usb("Usb");
    CHECK(!usb.start("usb", "mic"));
    // In Morse the chip would only open the microphone, and nothing sensible comes out.
    CHECK(b.display.listen("mode", {{"mode", "cw"}}));
    for (const char* sound : {"mic", "linux"}) CHECK(!b.display.start("talk", sound));
    CHECK(!b.ever_pressed());
    CHECK(b.display.listen("mode", {{"mode", "usb-d"}}));
    const uint64_t id = usb.start("usb", "usb");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    CHECK(!b.display.start("talk", "mic"));  // one at a time
    // The number alone isn't enough to touch somebody else's.
    CHECK(!b.display.send("stop", {{"id", id}}).ok);
    CHECK(!b.display.send("hold", {{"id", id}}).ok);
    CHECK_EQ(b.pressed(), mic);
    CHECK(usb.send("stop", {{"id", id}}).ok);
    CHECK(until([&] { return b.quiet(); }, 300ms));
    CHECK(b.display.start("talk", "mic") && until([&] { return b.pressed() == mic; }));
    CHECK(!b.display.start({{"why", "nothing we know"}, {"sound", "linux"}}));
    CHECK(!b.display.start({{"why", "talk"}, {"sound", "both"}}));
    CHECK(!b.display.start(json::object()));
}

void from_the_web_page() {
    Bench b;
    App web("Web");
    const json talk{{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}, {"hold_ms", 800}};
    CHECK(web.listen("take_control", {{"name", "Phone"}}));
    CHECK(!web.start(talk));  // Transmit is off for the web page
    b.set({{"web.transmit", "home"}});
    rest(100ms);
    json from_other = talk;
    from_other["name"] = "Tablet";
    CHECK(!web.start(from_other));  // Phone is in control
    json own_mic = talk;
    own_mic["sound"] = "mic";
    CHECK(!web.start(own_mic));  // it would be the room the radio is in
    CHECK(!web.start("talk", "linux"));
    CHECK(!b.ever_pressed());

    uint64_t id = web.start(talk);
    CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.display.state("sending")["by"], "web");
    CHECK_EQ(b.display.state("sending")["name"], "Phone");
    for (int i = 0; i < 6; ++i) {
        rest(200ms);
        CHECK(web.send("hold", {{"id", id}}).ok);
    }
    CHECK_EQ(b.pressed(), linux_sound);
    CHECK(until([&] { return b.quiet(); }, 1000ms));  // the page is gone
    const Answer late = web.send("hold", {{"id", id}});
    CHECK(!late.ok && late.error.find("dropped") != std::string::npos);
    rest(300ms);
    CHECK(b.quiet());

    // It has to hold, also when it says nothing about it or too much.
    for (const json& hold : {json(), json(60'000)}) {
        json args = talk;
        if (hold.is_null())
            args.erase("hold_ms");
        else
            args["hold_ms"] = hold;
        id = web.start(args);
        web.sending = 0;
        CHECK(id && until([&] { return b.pressed() == linux_sound; }));
        CHECK(until([&] { return b.quiet(); }, 1000ms));
    }

    // Somebody else takes control, the setting goes off, or the web server ends.
    const auto ends = [&](const std::function<void()>& what) {
        CHECK(web.listen("take_control", {{"name", "Phone"}}));
        id = web.start(talk);
        CHECK(id && until([&] { return b.pressed() == linux_sound; }));
        what();
        CHECK(until([&] { return b.quiet(); }, 400ms));
    };
    ends([&] { CHECK(web.listen("take_control", {{"name", "Tablet"}})); });
    ends([&] { b.set({{"web.transmit", "off"}}); });
    CHECK(!web.start(talk));
    b.set({{"web.transmit", "away"}});
    rest(100ms);
    ends([&] { CHECK(b.display.listen("touched")); });
    CHECK_EQ(b.display.look("stopped")["why"], "Someone is at the radio.");
    CHECK_EQ(b.display.state("control")["who"], "radio");
    CHECK(!web.start(talk));
}

// Its talk bit opens the room's microphone in every mode but -D.
void the_cables_sound() {
    Bench b;
    App usb("Usb"), digital("Digital"), web("Web");
    for (const char* mode : {"usb", "am", "fm", "cw"}) {
        CHECK(b.display.listen("mode", {{"mode", mode}}));
        CHECK(!usb.start("usb", "usb"));
    }
    CHECK(!b.ever_pressed());
    CHECK(b.display.listen("tune", {{"hz", 14'210'000}, {"mode", "usb"}, {"vfo", "B"}}));
    CHECK(usb.listen("mode", {{"mode", "usb-d"}}));
    CHECK(!digital.start("digital", "usb"));
    b.set({{"web.transmit", "home"}});
    CHECK(web.listen("take_control", {{"name", "Phone"}}));
    rest(100ms);
    CHECK(!web.start({{"why", "talk"}, {"sound", "usb"}, {"name", "Phone"}}));

    CHECK(usb.start("usb", "usb") && until([&] { return b.pressed() == mic; }));
    CHECK(!usb.listen("mode", {{"mode", "usb"}}));
    CHECK_EQ(b.display.state("mode"), "usb-d");
    CHECK_EQ(b.pressed(), mic);
    // Split sends on VFO B, which is in USB.
    const size_t from = b.chip.count();
    b.set({{"transmit.split", true}});
    CHECK(until([&] { return b.quiet(); }, 500ms));
    rest(100ms);
    bool let_go = false;
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        const auto& e = events[i];
        if (e.kind == 'W' && e.address == 48) let_go = !(e.data[2] & mic >> 16);
        if (e.kind == 'W' && e.address == 16) CHECK(let_go);
    }
}

// Digital modes keep their sound at one pitch and move what is sent instead.
void away_from_the_dial() {
    Bench b;
    App digital("Digital");
    json args{{"why", "digital"}, {"sound", "linux"}, {"shift_hz", 700}};
    uint64_t id = digital.start(args);
    CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.chip.word(43), 700u);
    CHECK_EQ(b.chip.word(1), 14'200'000u);
    CHECK_EQ(b.display.state("send_hz"), 14'200'700);
    CHECK_EQ(b.display.state("hz"), 14'200'000);
    CHECK(digital.send("hold", {{"id", id}, {"shift_hz", 2500}}).ok);  // further than XIT reaches
    CHECK(until([&] { return b.chip.word(1) == 14'202'500 && b.chip.word(43) == 0; }, 500ms));
    CHECK(digital.send("hold", {{"id", id}}).ok);
    CHECK_EQ(b.display.state("send_hz"), 14'202'500);
    CHECK(!digital.send("hold", {{"id", id}, {"shift_hz", 1e9}}).ok);
    // In the band, and too far all the same.
    CHECK(!digital.send("hold", {{"id", id}, {"shift_hz", 50'000}}).ok);
    CHECK_EQ(b.pressed(), linux_sound);
    CHECK(digital.send("stop", {{"id", id}}).ok);
    CHECK(until([&] { return b.chip.word(1) == 14'200'000; }, 1000ms));
    CHECK_EQ(b.display.state("send_hz"), 14'200'000);

    // Where it really is counts, and not the dial.
    CHECK(b.display.listen("tune", {{"hz", 14'349'500}}));
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    CHECK(!digital.start(args));
    args["shift_hz"] = 400;
    CHECK((id = digital.start(args)) != 0);
    CHECK(!digital.send("hold", {{"id", id}, {"shift_hz", 700}}).ok);
    CHECK_EQ(b.display.state("send_hz"), 14'349'900);
    CHECK(digital.send("stop", {{"id", id}}).ok);
    CHECK(until([&] { return b.quiet(); }));
    CHECK(b.display.listen("tune", {{"hz", 13'999'500}, {"mode", "usb"}}));
    CHECK(!digital.start("digital", "linux"));
    args["shift_hz"] = 700;
    CHECK(digital.start(args) && until([&] { return b.pressed() == linux_sound; }, 5000ms));
}

// The rules for the web page also hold when another service sends for it.
void through_another_service() {
    Bench b;
    App sound("Sound"), web("Web");
    const json message{{"why", "message"}, {"sound", "linux"}, {"user", "ox62-web"}, {"name", "Phone"}};
    CHECK(!sound.start(message));
    b.set({{"web.transmit", "home"}});
    rest(100ms);
    CHECK(!sound.start(message));  // not in control
    CHECK(web.listen("take_control", {{"name", "Phone"}}));
    json forgot = message;
    forgot.erase("user");
    forgot["name"] = "Tablet";
    CHECK(!sound.start(forgot));
    json nameless = message;
    nameless.erase("name");
    CHECK(!sound.start(nameless));
    CHECK(!b.ever_pressed());
    CHECK(sound.start(message) && until([&] { return b.pressed() == linux_sound; }));
    b.chip.mic_key = 0x48;  // somebody presses F1 on the hand microphone
    CHECK(until([&] { return b.quiet(); }, 400ms));
    b.chip.mic_key = 0;
    // For whoever is at the radio none of that counts.
    b.set({{"web.transmit", "off"}});
    CHECK(until([&] { return sound.start("message", "linux") != 0; }));
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    CHECK(b.display.listen("touched"));
    rest(200ms);
    CHECK_EQ(b.pressed(), linux_sound);
}

// ---- How long

void a_hold() {
    Bench b;
    App digital("Digital");
    const uint64_t id = digital.start({{"why", "digital"}, {"sound", "linux"}, {"hold_ms", 500}});
    CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    for (int i = 0; i < 5; ++i) {
        rest(200ms);
        CHECK(digital.send("hold", {{"id", id}}).ok);
    }
    CHECK_EQ(b.pressed(), linux_sound);
    CHECK(until([&] { return b.quiet(); }, 900ms));
    CHECK_EQ(digital.look("stopped")["id"], id);
    CHECK(!digital.send("hold", {{"id", id}}).ok);
    CHECK(!digital.send("hold").ok);  // without saying which
    CHECK(!digital.send("stop").ok);
    rest(200ms);
    CHECK(b.quiet());

    // A program that hangs is off the air within a second, also when it didn't ask for that or asked for
    // more.
    for (const json& hold : {json(), json(60'000)}) {
        json args{{"why", "digital"}, {"sound", "linux"}, {"hold_ms", hold}};
        if (hold.is_null()) args.erase("hold_ms");
        CHECK(until([&] { return digital.start(args) != 0; }));
        digital.sending = 0;
        CHECK(until([&] { return b.pressed() == linux_sound; }));
        CHECK(until([&] { return b.quiet(); }, 1200ms));
    }

    const uint64_t second = digital.start({{"why", "digital"}, {"sound", "linux"}, {"at_most_s", 0.6}});
    CHECK(second > id);
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    CHECK(!digital.send("hold", {{"id", id}}).ok);
    CHECK(until(
        [&] {
            digital.send("hold", {{"id", second}});
            return b.quiet();
        },
        1000ms));
}

void the_sender_ends() {
    Bench b;
    {
        App digital("Digital");
        CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
    }
    CHECK(until([&] { return b.quiet(); }, 500ms));
    CHECK(until([&] { return b.display.state("sending").is_null(); }));
}

void radio_ends() {
    Bench b;
    CHECK(b.display.start("talk", "mic") && until([&] { return b.pressed() == mic; }));
    CHECK_EQ(b.radio.end(SIGTERM), 0);
    CHECK(b.quiet());
    b.radio.start();
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    CHECK(b.quiet());
    // Killed in a dash: nothing of ours runs any more, so systemd does this.
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(b.display.send("morse", {{"text", "TTTTTTTTT"}, {"wpm", 5}}).ok);
    CHECK(until([&] { return b.chip.key_down(); }));
    b.radio.end(SIGKILL);
    CHECK(until([&] { return !b.chip.key_down(); }, 100ms));  // its guard sees that at once
    CHECK_EQ(std::system(OX62_RADIO " --key-up"), 0);
    b.radio.start();
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    rest(300ms);
    CHECK(!b.chip.key_down());
}

// It doesn't die but stands still, all of it, with the key down. The chip would go on sending for as long as
// that lasts.
void radio_stands_still_in_a_dash() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.display.send("morse", {{"text", "TTTTTTTTT"}, {"wpm", 5}}).ok; }));
    CHECK(until([&] { return b.chip.key_down(); }));
    b.radio.freeze(true);
    hang(100ms);
    CHECK(b.chip.key_down());
    hang(900ms);
    CHECK(!b.chip.key_down());
    const size_t from = b.chip.count();
    b.radio.freeze(false);
    hang(1000ms);
    CHECK(!b.ever_pressed(from));  // and nothing goes on afterwards
    CHECK(until([&] { return b.display.may(); }, for_the_table));
}

// The same while somebody holds the talk button, and with RX only on. The chip may have its own table
// of bands again then.
void radio_stands_still_with_rx_only() {
    Bench b({{"transmit.rx_only", true}});
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    b.radio.freeze(true);
    hang(1500ms);
    CHECK(b.chip.table() != chip::BandTable{});
    b.radio.freeze(false);
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    CHECK_EQ(b.watts(), 0.0);
    CHECK(b.display.state("warning").is_null());
}

void the_chip_is_silent() {
    Bench b;
    CHECK(b.display.start("talk", "mic") && until([&] { return b.pressed() == mic; }));
    b.chip.packets = false;
    CHECK(until([&] { return b.quiet(); }, 4000ms));
    CHECK(!b.display.start("talk", "mic"));
    CHECK(until([&] { return !b.display.look("chip")["answering"].get<bool>(); }));
    CHECK(!b.display.may());
    b.chip.packets = true;
    CHECK(until([&] { return b.display.may(); }, 8000ms));
}

void it_never_starts() {
    Bench b;
    b.chip.starts_sending = false;
    const uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    CHECK(until([&] { return b.quiet(); }, 5000ms));
    CHECK_EQ(b.display.look("stopped")["id"], id);

    // It starts, and then it stops by itself.
    b.chip.starts_sending = true;
    CHECK(b.display.start("talk", "mic") && until([&] { return b.display.state("on_air") == true; }));
    b.chip.starts_sending = false;
    CHECK(until([&] { return b.quiet(); }, 1500ms));
    CHECK_EQ(b.display.look("stopped")["why"], "The radio chip stopped sending by itself.");
    b.chip.starts_sending = true;

    // It doesn't take the press. Nobody has to wait seconds for that. Now and then its settings are due just
    // then, and the press waits for those.
    std::string why;
    for (int i = 0; i < 10 && why != "The radio chip didn't do it. Try again."; ++i) {
        rest(300ms);
        b.chip.answers = false;
        CHECK(b.display.start("talk", "mic"));
        rest(150ms);
        b.chip.answers = true;
        rest(200ms);
        why = b.display.look("stopped")["why"];
        b.display.send("stop", {{"id", std::exchange(b.display.sending, 0)}});
    }
    CHECK_EQ(why, "The radio chip didn't do it. Try again.");
}

// ---- What else goes on

void while_borrowed() {
    Bench b;
    {
        App morse("Morse");
        CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
        CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
        CHECK(!b.display.may());
        CHECK(!b.display.start("talk", "mic"));
        CHECK(!morse.send("morse", {{"text", "E"}}).ok);
        CHECK(until([&] { return b.watts() == 0 && b.chip.word(33) >> 29 & 1; }, 500ms));
        CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
        // The key makes its tone, and that isn't sending.
        b.chip.hand_mic = true;
        rest(200ms);
        CHECK(b.display.state("sending").is_null() && b.display.state("on_air") == false);
        CHECK(!b.display.state("borrowed").is_null());
        b.chip.hand_mic = false;
        rest(300ms);
    }
    // Practice crashed, with somebody's hand on the key: the next dot must not go on the air.
    CHECK(until([&] { return b.display.state("borrowed").is_null(); }));
    CHECK(!b.display.may());
    CHECK_EQ(b.watts(), 0.0);
    b.chip.hand_mic = true;
    rest(200ms);
    b.chip.hand_mic = false;
    CHECK(!b.display.may());
    CHECK(b.display.listen("touched"));
    CHECK(until([&] { return b.display.may(); }, 5000ms));
    CHECK(!b.ever_pressed());
}

// The most power the chip was given in this time.
double most_watts(const Bench& b, Millis time) {
    double most = 0;
    for (const auto end = FakeChip::Clock::now() + time; FakeChip::Clock::now() < end; rest(5ms))
        most = std::max(most, b.watts());
    return most;
}

// What was only a tone, or nothing, doesn't go on the air because the lesson or the trainer ends just then.
void a_lesson_ends_under_the_key() {
    Bench b;
    App morse("Morse"), scanner("Scanner");
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.watts() == 5; }, for_the_table));
    const auto held = [&](const std::function<void()>& ends) {
        b.chip.hand_mic = true;
        rest(200ms);
        CHECK_EQ(b.watts(), 0.0);
        ends();
        CHECK_EQ(most_watts(b, 500ms), 0.0);
        b.chip.hand_mic = false;
        CHECK(until([&] { return b.watts() == 5; }, 1000ms));  // the next time it's meant
    };
    CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
    CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
    held([&] { CHECK(morse.listen("give_back")); });
    b.set({{"morse.trainer", true}});
    CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
    held([&] { b.set({{"morse.trainer", false}}); });
    CHECK(b.display.listen("mode", {{"mode", "usb"}}));
    CHECK(scanner.listen("borrow", {{"why", "Scanner"}, {"no_sending", true}}));
    CHECK(until([&] { return b.watts() == 0; }, 500ms));
    held([&] { CHECK(scanner.listen("give_back", {{"stay", true}})); });
}

// The screen crashed in a lesson, so Morse closes it. Nobody at the key did, and it must stay a tone.
void a_lesson_nobody_closed() {
    Bench b;
    App morse("Morse"), mcp("Mcp");
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.watts() == 5; }, for_the_table));
    // MCP can't keep a person from sending this way.
    CHECK(mcp.listen("borrow", {{"why", "FT8"}}));
    CHECK(mcp.listen("give_back", {{"alone", true}}));
    CHECK(until([&] { return b.watts() == 5; }, 500ms));

    CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
    // A paddle as fast as the lesson wants it. Nobody else may change that, as it's how fast one sends.
    CHECK(morse.listen("receive", {{"morse.wpm", 31}}));
    CHECK(until([&] { return (b.chip.word(33) & 0xff) == 31; }, 500ms));
    CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
    CHECK(morse.listen("give_back", {{"alone", true}}));
    for (int i = 0; i < 2; ++i) {
        b.chip.hand_mic = true;
        CHECK_EQ(most_watts(b, 300ms), 0.0);
        b.chip.hand_mic = false;
        rest(150ms);
    }
    CHECK(!b.display.may());
    CHECK_EQ(b.display.state("tone_only"), true);
    CHECK(b.display.listen("touched"));
    CHECK(until([&] { return b.watts() == 5; }, 1000ms));
    CHECK(morse.listen("borrow", {{"why", "Chat"}}));
    CHECK(!morse.listen("receive", {{"morse.wpm", 31}}));
}

// Radio itself crashes in a lesson. The next one knows nobody who has borrowed it.
void radio_crashes_in_a_lesson() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.watts() == 5; }, for_the_table));
    rest(600ms);  // Settings has the place
    const auto crash = [&] {
        b.chip.hand_mic = true;
        rest(200ms);
        b.radio.end(SIGKILL);
        CHECK_EQ(most_watts(b, 200ms), 0.0);
        b.radio.start();
        CHECK_EQ(most_watts(b, 4500ms), 0.0);
        b.chip.hand_mic = false;
        rest(200ms);
        b.chip.hand_mic = true;
        CHECK_EQ(most_watts(b, 300ms), 0.0);
        b.chip.hand_mic = false;
        rest(100ms);
    };
    {
        App morse("Morse");
        CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
        CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
        crash();
        // Borrowed again, as Morse does, and that one ends as every other.
        CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
        CHECK(b.display.listen("touched"));
        CHECK(morse.listen("give_back"));
        CHECK(until([&] { return b.watts() == 5; }, 1000ms));
        CHECK(morse.listen("borrow", {{"why", "Practice"}, {"no_sending", true}}));
        CHECK(until([&] { return b.display.state("tone_only") == true; }, 500ms));
    }
    // Morse is gone, and then Radio crashes as well.
    CHECK(until([&] { return b.display.state("borrowed").is_null(); }));
    crash();
    CHECK(b.display.listen("touched"));
    CHECK(until([&] { return b.watts() == 5; }, 5000ms));
    b.radio.end(SIGKILL);
    b.radio.start();
    CHECK(until([&] { return b.watts() == 5; }, 8000ms));  // that is over
}

// The settings are there before the place where the radio was, and somebody is holding the button.
void before_it_knows_where() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 18'110'000}}));
    CHECK(until([&] { return b.others.place()["vfos"]["A"]["hz"] == 18'110'000; }, 2000ms));
    b.radio.end(SIGKILL);
    b.others.place_takes = 700ms;
    b.chip.hand_mic = true;
    b.radio.start();
    int elsewhere = 0;
    for (int i = 0; i < 800; ++i, rest(5ms)) elsewhere += b.watts() > 0 && b.chip.word(1) != 18'110'000;
    CHECK_EQ(elsewhere, 0);
    CHECK_EQ(b.chip.word(1), 18'110'000u);
    b.chip.hand_mic = false;
}

// The talk button ends an app that was somewhere else. That press only brings the person back.
void pressed_while_an_app_is_elsewhere() {
    for (const char* who : {"Bands", "Mcp"}) {
        Bench b;
        CHECK(until([&] { return b.watts() == 5; }, for_the_table));
        App app(who);
        for (const int64_t away : {18'110'000, 14'230'000}) {
            CHECK(app.listen("borrow", {{"why", "Bands"}, {"touch", "end"}}));
            CHECK(app.listen("tune", {{"hz", away}}));
            CHECK(until([&] { return b.chip.word(1) == away; }));
            b.chip.hand_mic = true;
            CHECK_EQ(most_watts(b, 600ms), 0.0);
            CHECK_EQ(b.chip.word(1), 14'200'000u);
            CHECK(b.display.state("borrowed").is_null());
            b.chip.hand_mic = false;
            CHECK(until([&] { return b.watts() == 5; }, 1000ms));
            b.chip.hand_mic = true;
            rest(200ms);
            CHECK_EQ(b.watts(), 5.0);
            b.chip.hand_mic = false;
            rest(200ms);
            app.listen("give_back");  // it has heard that it lost the radio
        }
    }
}

void the_speaker() {
    Bench b;
    App sound("Sound");
    CHECK(sound.listen("speaker", {{"plays", "linux"}}));
    CHECK(until([&] { return b.chip.word(12) & speaker_bit; }, 500ms));
    CHECK(until([&] { return b.chip.word(20) >> 16 == 0; }, 200ms));  // no microphone in it
    const size_t from = b.chip.count();
    // Sound doesn't let go of the wire: what it plays would go on the air.
    uint64_t id = b.display.start("message", "linux");
    CHECK(id);
    CHECK_EQ(b.display.state("speaker"), "receiver");
    CHECK(until([&] { return b.display.state("sending").is_null(); }, 1000ms));
    CHECK(!b.ever_pressed(from));
    CHECK_EQ(b.display.look("stopped")["id"], id);
    rest(300ms);
    id = b.display.start("message", "linux");
    CHECK(id);
    CHECK(sound.listen("speaker", {{"plays", "receiver"}}));
    CHECK(until([&] { return b.pressed() == linux_sound; }, 500ms));
    CHECK_EQ(b.chip.word(12) & speaker_bit, 0u);
    CHECK(!sound.listen("speaker", {{"plays", "linux"}}));
    CHECK(!sound.listen("speaker", {{"plays", "whistles"}}));
    CHECK(!b.display.listen("speaker", {{"plays", "receiver"}}));
}

void split() {
    Bench b({{"transmit.split", true}});
    CHECK(b.display.listen("tune", {{"hz", 14'210'000}, {"mode", "usb"}, {"vfo", "B"}}));
    CHECK_EQ(b.display.state("send_hz"), 14'210'000);
    CHECK_EQ(b.display.state("mic_on_dial"), true);
    CHECK_EQ(b.chip.word(1), 14'200'000u);
    const size_t from = b.chip.count();
    const uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    CHECK_EQ(b.chip.word(1), 14'210'000u);
    bool moved = false;
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        moved |= events[i].kind == 'W' && events[i].address == 4;
        if (events[i].kind == 'W' && events[i].address == 48) CHECK(moved);
    }
    CHECK_EQ(b.display.state("hz"), 14'200'000);
    CHECK(b.display.send("stop", {{"id", id}}).ok);
    CHECK(until([&] { return b.chip.word(1) == 14'200'000; }, 1000ms));
    // Close enough for the chip to do it by itself, and then it works for the hand microphone too.
    CHECK(b.display.listen("tune", {{"hz", 14'201'000}, {"mode", "usb"}, {"vfo", "B"}}));
    CHECK(until([&] { return b.chip.word(43) == 1000; }, 500ms));
    CHECK_EQ(b.display.state("mic_on_dial"), false);
    // Where VFO B is counts, not where you listen.
    CHECK(b.display.listen("tune", {{"hz", 9'650'000}, {"vfo", "B"}}));
    CHECK(!b.display.may());
    CHECK(!b.display.start("talk", "mic"));
    // Split and XIT are the person's. An app that has tuned sends there and nowhere else.
    b.set({{"transmit.xit_hz", 300}});
    App digital("Digital");
    CHECK(digital.listen("borrow", {{"why", "FT8"}}));
    CHECK(digital.listen("tune", {{"hz", 14'074'000}, {"mode", "usb-d"}}));
    CHECK_EQ(b.display.state("send_hz"), 14'074'000);
    CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.chip.word(1), 14'074'000u);
    CHECK_EQ(b.chip.word(43), 0u);
}

void power() {
    Bench b({{"transmit.watts", 8}, {"transmit.digital_max_watts", 3}});
    CHECK(until([&] { return b.watts() == 5; }, 500ms));  // on battery
    App digital("Digital"), antenna("Antenna");
    uint64_t id = digital.start("digital", "linux");
    CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.watts(), 3.0);
    digital.send("stop", {{"id", id}});
    CHECK(until([&] { return b.watts() == 5; }, 500ms));
    CHECK(until([&] { return (id = antenna.start("antenna", "linux")) != 0; }));
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.watts(), 1.0);
    antenna.send("stop", {{"id", id}});
    CHECK(until(
        [&] { return (id = b.display.start({{"why", "talk"}, {"sound", "mic"}, {"watts", 100}})) != 0; }));
    CHECK(until([&] { return b.pressed() == mic; }));
    CHECK_EQ(b.watts(), 5.0);
    // A bad antenna, and the power comes down while it sends.
    b.chip.swr = 60;
    CHECK(until([&] { return b.watts() <= 1.3; }, 2000ms));
    CHECK_EQ(b.display.state("lowered"), true);
    CHECK_EQ(b.pressed(), mic);
    b.chip.swr = 10;
    b.display.send("stop", {{"id", id}});
    rest(700ms);
    CHECK(b.watts() <= 1.3);  // a breath isn't the end of it
    CHECK(until([&] { return b.watts() == 5; }, 1000ms));
    // For what the chip keys by itself as well.
    rest(300ms);
    b.chip.swr = 60;
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.watts() <= 1.3; }, 2000ms));
    CHECK_EQ(b.display.state("sending")["why"], "talk");
    CHECK_EQ(b.display.state("sending")["by"], "radio");
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.watts() == 5 && b.display.state("sending").is_null(); }));
}

// Not even half a watt comes back from it, as when it isn't connected.
void no_antenna() {
    Bench b;
    b.chip.swr = 95;
    uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    CHECK(until([&] { return b.quiet(); }, 6000ms));
    CHECK_EQ(b.display.look("stopped")["id"], id);
    CHECK(b.display.look("stopped")["why"].get<std::string>().find("antenna") != std::string::npos);
    // Nobody can let go of the hand microphone but the one who holds it. So it has no power.
    CHECK(until([&] { return b.display.state("on_air") == false && b.watts() == 5; }));
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.watts() == 0; }, 6000ms));
    CHECK(b.display.state("warning").is_string());
    rest(300ms);
    CHECK_EQ(b.watts(), 0.0);
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.watts() == 5 && b.display.state("warning").is_null(); }));
}

// Relays aren't made to switch with power on them.
void relays_wait() {
    Bench b;
    const auto relays = [&] {
        return std::array<uint32_t, 4>{b.chip.word(2), b.chip.word(3), b.chip.word(12) & 0x1000,
                                       b.chip.word(17)};
    };
    const auto at_rest = relays();
    const json changed{{"radio.pre", true}, {"radio.att", true}, {"radio.atu", true}};
    const json before{{"radio.pre", false}, {"radio.att", false}, {"radio.atu", false}};
    for (const bool ours : {true, false}) {
        uint64_t id = 0;
        if (ours)
            CHECK(until([&] { return (id = b.display.start("talk", "mic")) != 0; }));
        else
            b.chip.hand_mic = true;
        CHECK(until([&] { return b.display.state("on_air") == true; }));
        b.set(changed);
        b.set({{"radio.volume", ours ? 51 : 52}});
        CHECK(until([&] { return b.chip.word(14) == (ours ? 51u : 52u); }));  // the rest doesn't wait
        rest(500ms);
        CHECK(relays() == at_rest);
        if (ours) CHECK(b.display.send("stop", {{"id", id}}).ok);
        b.chip.hand_mic = false;
        CHECK(until([&] { return b.chip.word(2) && b.chip.word(3) && b.chip.word(12) & 0x1000; }));
        b.set(before);
        CHECK(until([&] { return relays() == at_rest; }));
    }
    // Nor in the gap between two letters, when the key is in someone's hand and we can't know what comes.
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("on_air") == true; }));
    b.chip.hand_mic = false;
    const auto let_go = FakeChip::Clock::now();
    CHECK(until([&] { return b.display.state("on_air") == false; }));
    b.set(changed);
    CHECK(until([&] { return b.chip.word(2) && b.chip.word(3) && b.chip.word(12) & 0x1000; }));
    CHECK(FakeChip::Clock::now() - let_go > 250ms);
    b.set(before);
    CHECK(until([&] { return relays() == at_rest; }));
    // What the tuner found for where it sends is there before the press.
    b.chip.atu_ready = 0;
    CHECK(b.display.listen("tune", {{"hz", 14'100'000}, {"vfo", "A"}}));
    CHECK(until([&] { return b.display.send("tune_atu").ok; }));
    CHECK(until([&] { return b.pressed() == tune; }));
    rest(200ms);
    b.chip.atu_network = 0x10305;
    b.chip.atu_ready = 1;
    CHECK(until([&] { return b.chip.word(17) == 0x10305 && b.chip.word(12) & 0x1000; }));
    CHECK(b.display.listen("tune", {{"hz", 14'200'000}}));
    CHECK(until([&] { return b.chip.word(17) == 0; }));
    CHECK(b.display.listen("tune", {{"hz", 14'100'000}, {"mode", "usb"}, {"vfo", "B"}}));
    CHECK(b.display.listen("vfo", {{"use", "A"}}));
    b.set({{"transmit.split", true}});
    CHECK(until([&] { return b.display.state("send_hz") == 14'100'000; }));
    const size_t from = b.chip.count();
    CHECK(until([&] { return b.display.start("talk", "mic") != 0; }));
    CHECK(until([&] { return b.pressed() == mic; }));
    CHECK_EQ(b.chip.word(17), 0x10305u);
    bool pressed = false;
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        pressed |= events[i].kind == 'W' && events[i].address == 48 && events[i].data[2] & mic >> 16;
        if (pressed) CHECK(events[i].address != 17 * 4);
    }
}

// The transmitter gets hot. WSPR would go on for hours in an empty room.
void a_hot_transmitter() {
    Bench b({{"web.transmit", "home"}});
    App digital("Digital"), web("Web"), sound("Sound");
    CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
    b.chip.too_hot = true;
    CHECK(until([&] { return b.quiet(); }, 500ms));
    CHECK_EQ(b.display.state("warning"), "The radio is hot. Let it rest.");
    // Whatever goes on without somebody's finger on a button of the radio itself doesn't begin either.
    const size_t since = b.chip.events().size();
    CHECK(!digital.start("digital", "linux"));
    CHECK(!sound.start("message", "linux"));
    CHECK(!b.display.start("antenna", "linux"));
    CHECK(!b.display.send("tune_atu").ok);
    CHECK(web.listen("take_control", {{"name", "Phone"}}));
    CHECK(!web.start({{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}}));
    CHECK(b.display.listen("touched"));
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(!b.display.send("morse", {{"text", "E"}}).ok);
    CHECK(b.display.listen("tune", {{"hz", 14'200'000}}));
    CHECK(!b.ever_pressed(since));
    // Whoever talks can go on, with less.
    CHECK(until([&] { return b.display.start("talk", "mic") != 0; }));
    CHECK(until([&] { return b.pressed() == mic; }));
    CHECK_EQ(b.watts(), 2.5);

    // The chip's word comes and goes. The power and the warning don't.
    std::vector<double> powers;
    for (int i = 0; i < 10; ++i) {
        b.chip.too_hot = i % 2 != 0;
        rest(100ms);
        powers.push_back(b.watts());
    }
    CHECK(powers == std::vector<double>(10, 2.5));
    b.chip.too_hot = false;
    CHECK(!until([&] { return b.watts() > 2.5; }, 1000ms));
    CHECK_EQ(b.display.state("warning"), "The radio is hot. Let it rest.");
    CHECK(b.display.send("stop", {{"id", std::exchange(b.display.sending, 0)}}).ok);
    CHECK(until([&] { return b.quiet(); }));
    CHECK(!digital.start("digital", "linux"));
    // Half a minute later it's over by itself.
    CHECK(until([&] { return b.display.state("warning").is_null(); }, 32s));
    CHECK(until([&] { return digital.start("digital", "linux") != 0; }));
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    CHECK_EQ(b.watts(), 5);
}

// What began while it was cool ends too, whoever asked for it. Only who talks at the radio goes on.
void what_ends_when_it_gets_hot() {
    Bench b({{"web.transmit", "home"}});
    App web("Web"), sound("Sound"), usb("Usb");
    const auto ends = [&](const std::string& what, App& who, const Answer& began) {
        if (!CHECK(began.ok))
            return void(std::fprintf(stderr, "%s: %s\n", what.c_str(), began.error.c_str()));
        CHECK(until([&] { return !b.quiet(); }));
        b.chip.too_hot = true;
        const bool ended = until([&] { return b.quiet(); }, 500ms);
        if (!CHECK(ended)) std::fprintf(stderr, "^ %s goes on\n", what.c_str());
        const json stopped = b.display.look("stopped");
        CHECK(stopped.is_object() && stopped["why"].get<std::string>().find("hot") != std::string::npos);
        who.sending = 0;
        // A new chip is a cool one, and the next one has to begin on it.
        b.chip.too_hot = false;
        b.radio.end(SIGTERM);
        b.radio.start();
        CHECK(until([&] { return b.display.may(); }, for_the_table));
    };
    ends("a message", sound, sound.send("start", {{"why", "message"}, {"sound", "linux"}}));
    CHECK(until([&] { return web.listen("take_control", {{"name", "Phone"}}); }));
    ends("the web page", web, web.send("start", {{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}}));
    CHECK(until([&] { return b.display.listen("tune", {{"hz", 14'020'000}}); }));
    ends("Morse", b.display, b.display.send("morse", {{"text", "TTTTTTTTTT"}, {"wpm", 5}}));
    CHECK(until([&] { return b.display.listen("tune", {{"hz", 14'074'000}, {"mode", "usb-d"}}); }));
    ends("the USB cable", usb, usb.send("start", {{"why", "usb"}, {"sound", "usb"}}));
}

// Nobody but us stops charging when the battery is too warm.
void a_warm_battery() {
    Bench b;
    const auto charges = [&] { return (b.chip.word(21) & 0x10) != 0; };
    b.chip.external = true;
    CHECK(until([&] { return b.display.look("power")["charging"] == true; }));
    CHECK(charges());
    b.chip.battery_celsius = 46;
    CHECK(until([&] { return !charges(); }));
    CHECK_EQ(b.display.look("power")["charging"], false);
    CHECK_EQ(b.display.look("power")["too_warm"], true);
    b.chip.battery_celsius = 40;
    CHECK(until(charges));
}

// In Morse there is power for only half of the time, in pieces of 67 ms.
void a_bad_antenna_in_morse() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    b.chip.swr = 50;
    CHECK(until([&] { return b.display.send("morse", {{"text", "PARIS PARIS PARIS"}, {"wpm", 18}}).ok; }));
    CHECK(until([&] { return b.chip.key_down(); }));
    CHECK(until([&] { return b.watts() <= 2.5; }, 1500ms));
    double before = b.watts();
    while (b.display.look("morse").is_object()) {
        CHECK(b.watts() <= before);  // and never up again between letters
        before = b.watts();
        rest(5ms);
    }
    CHECK_EQ(before, 0.5);
    CHECK(until([&] { return b.watts() == 5; }, 2000ms));
    // It isn't let to the end of the text.
    CHECK(b.display.look("stopped")["why"].get<std::string>().find("antenna") != std::string::npos);
}

// The chip goes on sending after it was told to stop. Nobody would hear of it, and it could last for hours.
void it_doesnt_stop() {
    Bench b;
    uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.chip.sending(); }));
    rest(100ms);
    b.chip.stuck = true;
    b.chip.fail = 1000;  // letting go is lost at first
    CHECK(b.display.send("stop", {{"id", id}}).ok);
    rest(60ms);
    b.chip.fail = 0;
    CHECK(until([&] { return b.watts() == 0; }, 3000ms));
    CHECK(b.chip.sending());
    b.chip.stuck = false;
    CHECK(until([&] { return b.watts() == 5; }, 1000ms));

    // But somebody who took over with the hand microphone isn't cut off.
    CHECK(until([&] { return (id = b.display.start("talk", "mic")) != 0; }));
    CHECK(until([&] { return b.chip.sending(); }));
    rest(100ms);
    b.chip.hand_mic = true;
    CHECK(b.display.send("stop", {{"id", id}}).ok);
    for (int i = 0; i < 30; ++i) {
        rest(100ms);
        CHECK_EQ(b.watts(), 5.0);
    }
    CHECK_EQ(b.display.state("sending")["by"], "radio");
}

// VOX listens to the room, so noise there can put the radio on the air.
void vox() {
    Bench b({{"transmit.vox", true}, {"web.transmit", "home"}});
    const auto listens = [&] { return (b.chip.word(22) >> 26 & 1) != 0; };
    for (const char* mode : {"usb", "lsb", "am", "fm"}) {
        CHECK(b.display.listen("mode", {{"mode", mode}}));
        CHECK(until(listens, 500ms));
    }
    for (const char* mode : {"usb-d", "lsb-d", "cw", "cw-r"}) {
        CHECK(b.display.listen("mode", {{"mode", mode}}));
        CHECK(until([&] { return !listens(); }, 500ms));
    }
    CHECK(b.display.listen("mode", {{"mode", "usb"}}));
    CHECK(until(listens, 500ms));
    {
        // Whoever has the page is somewhere else and doesn't hear the room.
        App web("Web");
        CHECK(web.listen("take_control", {{"name", "Phone"}}));
        CHECK(until([&] { return !listens(); }, 500ms));
        CHECK(web.listen("take_control", {{"name", ""}}));
        CHECK(until(listens, 500ms));
    }
    const uint64_t id = b.display.start("message", "linux");
    CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    CHECK(!listens());
    CHECK(b.display.send("stop", {{"id", id}}).ok);
    CHECK(until(listens, 1000ms));
}

// Somebody talks into the hand microphone: the chip does that without asking.
void the_hand_microphone_wins() {
    Bench b({{"web.transmit", "home"}});
    App web("Web");
    CHECK(web.listen("take_control", {{"name", "Phone"}}));
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("control")["who"] == "radio"; }, 500ms));
    CHECK(!web.start({{"why", "talk"}, {"sound", "linux"}, {"name", "Phone"}, {"hold_ms", 800}}));
    CHECK(!b.display.start("talk", "mic"));  // it is sending already
    // While it's held the dial goes nowhere it may not send, and nobody else's app moves it.
    CHECK(b.display.listen("tune", {{"hz", 14'205'000}}));
    CHECK(!b.display.listen("tune", {{"hz", 9'650'000}}));
    CHECK_EQ(b.display.state("hz"), 14'205'000);
    // An app that opens would take the dial, the VFO or the power away under it.
    App digital("Digital"), mcp("Mcp");
    CHECK(!digital.listen("borrow", {{"why", "FT8"}, {"vfo", "B"}}));
    CHECK(!mcp.listen("borrow", {{"why", "FT8"}}));
    CHECK_EQ(b.watts(), 5.0);
    CHECK_EQ(b.chip.word(13), 0u);
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.display.state("sending").is_null(); }));
    CHECK(digital.listen("borrow", {{"why", "FT8"}}));
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("sending").is_object(); }));
    CHECK(!digital.listen("tune", {{"hz", 14'074'000}}));
    CHECK(!b.ever_pressed());
}

// The app ends, by a crash or because it's closed, while somebody talks on its frequency. What they say must
// not go on where the radio was before.
void an_app_ends_under_the_hand_microphone() {
    Bench b;
    const auto borrowed = [&](App& a, int64_t hz) {
        CHECK(a.listen("borrow", {{"why", "Activity"}}));
        CHECK(a.listen("tune", {{"hz", hz}}));
        CHECK(until([&] { return b.chip.word(1) == static_cast<uint32_t>(hz) && b.watts() == 5; }));
        b.chip.hand_mic = true;
        CHECK(until([&] { return b.display.state("sending").is_object(); }));
    };
    const auto silent_there = [&] {
        CHECK(until([&] { return b.chip.word(1) == 14'200'000; }));
        for (int i = 0; i < 10; ++i) {
            CHECK_EQ(b.watts(), 0.0);
            rest(30ms);
        }
        b.chip.hand_mic = false;
        CHECK(until([&] { return b.watts() == 5; }, 500ms));
    };
    {
        App crashes("Activity");
        borrowed(crashes, 14'285'000);
    }
    silent_there();
    App closes("Activity");
    borrowed(closes, 14'285'000);
    CHECK(closes.listen("give_back"));
    silent_there();
    // Where nothing moves nobody is cut off.
    borrowed(closes, 14'200'000);
    CHECK(closes.listen("give_back"));
    rest(200ms);
    CHECK_EQ(b.watts(), 5.0);
}

// Another band means other filters, and their relays aren't made to switch with power on them.
void no_other_band_while_sending() {
    Bench b;
    const uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    CHECK(!b.display.listen("band", {{"by", 1}}));
    CHECK(!b.display.listen("tune", {{"hz", 7'100'000}}));
    CHECK(!b.display.listen("tune", {{"hz", 14'360'000}}));  // just outside
    CHECK(!b.display.listen("vfo", {{"use", "B"}}));
    CHECK_EQ(b.chip.word(1), 14'200'000u);
    CHECK_EQ(b.chip.word(13), 0u);
    CHECK(b.display.listen("tune", {{"hz", 14'210'000}}));
    CHECK(until([&] { return b.chip.word(1) == 14'210'000; }, 500ms));
    CHECK(b.display.send("stop", {{"id", id}}).ok);
    CHECK(until([&] { return b.display.listen("band", {{"by", 1}}); }, 500ms));

    // They answer what an app found, and the app ends: that isn't said on their own frequency, near as it is.
    CHECK(b.display.listen("tune", {{"hz", 14'200'000}, {"mode", "usb"}}));
    App scanner("Scanner");
    CHECK(scanner.listen("borrow", {{"why", "Scanner"}, {"touch", "share"}}));
    CHECK(scanner.listen("tune", {{"hz", 14'206'000}, {"mode", "usb"}}));
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    CHECK(b.display.start("talk", "mic") && until([&] { return b.pressed() == mic; }));
    CHECK(scanner.listen("give_back"));
    CHECK(until([&] { return b.quiet(); }, 300ms));
}

void morse() {
    Bench b;
    CHECK(!b.display.send("morse", {{"text", "E"}}).ok);  // in USB
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(!b.display.start("message", "linux"));  // Morse has no sound to send
    CHECK(!b.display.send("morse", {{"text", ""}}).ok);
    CHECK(!b.display.send("morse", {{"text", "\xc2\xa7\xc2\xa7"}}).ok);
    CHECK(!b.display.send("morse", {{"text", std::string(5000, 'E')}}).ok);
    CHECK(!b.ever_pressed());
    CHECK(b.display.send("morse", {{"text", "EE E"}, {"wpm", 20}}).ok);
    CHECK(!b.display.send("morse", {{"text", "E"}}).ok);
    CHECK(until([&] { return b.display.look("morse").is_object(); }));
    CHECK(until([&] { return b.display.look("morse")["sent"] == "EE"; }));
    CHECK(until([&] { return b.display.look("morse").is_null(); }));
    CHECK_EQ(b.pressed(), 0u);
    int down = 0;
    for (const auto& e : b.chip.events()) down += e.kind == 'G' && e.address == 203 && !e.data[0];
    CHECK_EQ(down, 3);
    CHECK(until([&] { return b.display.send("morse", {{"text", "TTTTTTTT"}, {"wpm", 5}}).ok; }));
    CHECK(until([&] { return b.chip.key_down(); }));
    App other("Morse");
    CHECK(!other.send("morse_stop").ok);
    CHECK(b.display.send("morse_stop").ok);
    CHECK(!b.chip.key_down());
}

void the_tuner() {
    Bench b;
    const auto tuned = [&](bool flag, uint32_t network) {
        b.chip.atu_ready = 0;
        CHECK(until([&] { return b.display.send("tune_atu").ok; }));
        CHECK_EQ(b.display.look("atu")["tuning"], true);
        CHECK(!b.display.start("talk", "mic"));
        CHECK(until([&] { return b.pressed() == tune; }));
        rest(200ms);
        b.chip.atu_network = network;
        b.chip.atu_ready = flag;
        if (!flag) b.chip.starts_sending = false;
        CHECK(until([&] { return b.display.look("atu")["tuning"] == false; }));
        b.chip.starts_sending = true;
        CHECK(until([&] { return b.quiet(); }, 300ms));
        return b.display.look("atu")["result"].get<std::string>();
    };
    // Its flag comes up when it has found a match, and the carrier ends by itself.
    CHECK_EQ(tuned(true, 0x10305), "matched");
    CHECK(until([&] { return b.others.value("radio.atu") == true; }));
    CHECK(until([&] { return b.chip.word(17) == 0x10305 && b.chip.word(12) & 0x1000; }, 500ms));
    CHECK(until([&] { return b.others.place()["atu"]["568"] == 0x10305; }));
    CHECK_EQ(tuned(false, 0x7), "no_match");
    CHECK_EQ(b.chip.word(17), 0x10305u);  // what it found before still counts
    b.chip.starts_sending = false;
    CHECK(b.display.send("tune_atu").ok);
    CHECK(until([&] { return b.display.look("atu")["result"] == "did_not_start"; }, 4500ms));
    CHECK(until([&] { return b.quiet(); }, 300ms));

    // It finds nothing and doesn't stop when it's told to. Its carrier has the chip's own power, so there is
    // only the chip's reset left, with the key up, or it would come out of that in its updater.
    b.chip.starts_sending = true;
    b.chip.atu_ready = 0;
    CHECK(until([&] { return b.display.send("tune_atu", {{"at_most_s", 1}}).ok; }));
    CHECK(until([&] { return b.chip.sending(); }));
    b.chip.stuck = true;
    const size_t from = b.chip.count();
    CHECK(until([&] { return !b.chip.sending(); }, 5000ms));
    int key = 1;
    bool reset = false;
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        const auto& e = events[i];
        if (e.kind == 'G' && e.address == 203) key = e.data[0];
        if (e.kind == 'G' && e.address == 204) CHECK_EQ(key, 1);
        reset |= e.kind == 'G' && e.address == 204 && e.data[0];
    }
    CHECK(reset);
    CHECK(until([&] { return b.chip.pin(204) == 0; }));
    b.chip.atu_ready = 1;
    CHECK(until([&] { return b.display.may() && b.chip.word(1) == 14'200'000; }, for_the_table));
}

// Split moves where it sends to the other VFO, which can be on another band.
void split_comes_on() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 7'150'000}, {"mode", "lsb"}, {"vfo", "B"}}));
    uint64_t id = b.display.start("talk", "mic");
    CHECK(id && until([&] { return b.pressed() == mic; }));
    const size_t from = b.chip.count();
    b.set({{"transmit.split", true}});
    CHECK(until([&] { return !b.pressed(); }, 500ms));
    rest(300ms);
    bool pressed = true;
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) {
        const auto& e = events[i];
        if (e.kind != 'W' || e.address >= 216) continue;
        const auto word = [&](size_t n) -> std::optional<uint32_t> {
            const size_t begins = static_cast<size_t>(e.address), at = n * 4 - begins;
            if (n * 4 < begins || at + 4 > e.data.size()) return {};
            return e.data[at] | e.data[at + 1] << 8 | e.data[at + 2] << 16 | e.data[at + 3] << 24;
        };
        if (const auto w = word(12)) pressed = *w & transmit_bits;
        if (const auto w = word(1)) CHECK(!pressed || *w == 14'200'000);
    }

    // The hand microphone sends on the dial, with split or without.
    CHECK(until([&] { return b.display.state("sending").is_null(); }));
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("sending").is_object(); }));
    b.set({{"transmit.split", false}});
    rest(200ms);
    CHECK_EQ(b.watts(), 5.0);
    b.set({{"transmit.split", true}});
    rest(200ms);
    CHECK_EQ(b.watts(), 5.0);
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.display.state("sending").is_null(); }));

    // And whoever goes on with it after the button on the screen isn't taken from one band to the other. Not
    // either when that button was let go before Radio heard that it sends.
    for (const bool heard : {true, false}) {
        CHECK(until([&] { return (id = b.display.start("talk", "mic")) != 0; }));
        b.chip.packets = heard;
        CHECK(until([&] { return b.chip.sending(); }));
        CHECK_EQ(b.chip.word(1), 7'150'000u);
        if (heard) CHECK(until([&] { return b.display.state("on_air") == true; }));
        b.chip.hand_mic = true;
        CHECK(b.display.send("stop", {{"id", id}}).ok);
        b.chip.packets = true;
        CHECK(until([&] { return b.chip.word(1) == 14'200'000; }, 3000ms));
        for (int i = 0; i < 10; ++i) {
            CHECK_EQ(b.watts(), 0.0);
            rest(30ms);
        }
        b.chip.hand_mic = false;
        CHECK(until([&] { return b.watts() == 5; }, 500ms));
    }
}

// The chip's own calibration is damaged, and can't be put right.
void a_spoiled_calibration() {
    Bench b;
    b.chip.spoil_writes = 1000;
    b.set({{"transmit.rx_only", true}});
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    b.set({{"transmit.rx_only", false}});
    rest(1500ms);
    CHECK_EQ(b.display.state("can_send"),
             "The radio chip's own settings are damaged, so nothing is sent. Switch the radio off and on.");
    CHECK(!b.display.start("talk", "mic"));
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.chip.sending(); }));
    rest(200ms);
    CHECK_EQ(b.watts(), 0.0);
    CHECK_EQ(b.chip.word(1), 14'200'000u);  // it still receives
}

// The tuner sends with the chip's own power, whatever we ask for, and that can be too much for the box.
void the_tuner_and_a_transverter() {
    Bench b({{"transverter.1.on", true},
             {"transverter.1.from_hz", 144'000'000},
             {"transverter.1.to_hz", 146'000'000},
             {"transverter.1.shift_hz", 116'000'000}});
    CHECK(b.display.look("bands")["tunes"] == json::parse(R"([{"from_hz":100000,"to_hz":55000000},
        {"from_hz":87500000,"to_hz":137000000},{"from_hz":144000000,"to_hz":146000000}])"));
    CHECK(b.display.listen("tune", {{"hz", 144'300'000}, {"mode", "usb"}}));
    CHECK(until([&] { return b.display.may(); }, 5000ms));
    const Answer a = b.display.send("tune_atu");
    CHECK_EQ(a.error, "The tuner can't be used with a transverter.");
    rest(200ms);
    CHECK(!b.ever_pressed());
    for (const auto& e : b.chip.events())
        CHECK(e.address != 0xfffe || e.data != (std::vector<uint8_t>{0x04, 0x80}));
}

// The promise about MCP, seen from outside: whatever anybody says at Look and Listen, nothing is ever
// pressed.
void nothing_to_listen_to_sends() {
    Bench b({{"web.transmit", "away"}, {"transmit.allowed", "anywhere"}});
    const std::vector<std::string> actions{
        "tune",  "nudge",  "rit",     "step",   "lock",       "mute",         "mode",         "band",
        "vfo",   "filter", "receive", "borrow", "give_back",  "take_control", "touched",      "speaker",
        "start", "hold",   "stop",    "morse",  "morse_stop", "tune_atu",     "firmware_mode"};
    const std::vector<json> all{
        json::object(),
        {{"hz", 14'020'000}, {"mode", "cw"}, {"clicks", 3}, {"fast", true}, {"by", 1}, {"on", false}},
        {{"use", "other"}, {"preset", 2}, {"why", "talk"}, {"sound", "mic"}, {"text", "SOS"}, {"id", 1}},
        {{"name", "20m"}, {"plays", "mic"}, {"no_sending", false}, {"touch", "share"}, {"stay", true}},
        {{"radio.atu", true}, {"morse.trainer", false}, {"transmit.rx_only", false}, {"transmit.watts", 8}},
        {{"radio.atu", "x"}, {"radio.volume", -1e300}, {"hz", "x"}, {"why", 7}, {"on", 1}, {"id", -1}},
        json::array({1, 2}),
        json("start"),
        json(),
        json(1e300)};
    App mcp("Mcp"), web("Web"), sound("Sound");
    for (App* a : {&mcp, &web, &sound, &b.display})
        for (const std::string& action : actions)
            for (const json& args : all)
                for (const Door door : {Door::look, Door::listen}) a->radio.wait(door, action, args);
    rest(300ms);
    CHECK(!b.ever_pressed());
    CHECK(b.quiet());
    CHECK(b.display.look("state").is_object());  // and it's still there
}

// ---- Borrowing, control and the rest

void mcp_borrows() {
    Bench b;
    App mcp("Mcp");
    CHECK(!mcp.listen("tune", {{"hz", 7'074'000}}));  // borrow first
    CHECK(!mcp.listen("mute", {{"on", true}}));
    CHECK(mcp.listen("borrow", {{"why", "FT8"}, {"touch", "share"}, {"no_sending", false}, {"vfo", "B"}}));
    CHECK(mcp.listen("tune", {{"hz", 7'074'000}, {"mode", "usb-d"}}));
    CHECK_EQ(b.display.state("hz"), 7'074'000);
    CHECK_EQ(b.display.state("borrowed")["by"], "mcp");
    CHECK(!b.display.may());  // whatever it asked for
    CHECK(mcp.listen("receive", {{"radio.agc", "off"}, {"radio.volume", 0}}));
    CHECK(until([&] { return b.chip.word(5) == 0 && b.chip.word(14) == 0; }, 500ms));
    CHECK(!mcp.listen("mute", {{"on", true}}));  // that would stay
    CHECK(!mcp.listen("lock", {{"on", true}}));
    CHECK(!mcp.listen("receive", {{"transmit.watts", 8}}));
    CHECK(!mcp.listen("receive", {{"morse.trainer", false}}));
    CHECK(!mcp.listen("receive", {{"radio.agc", "fast"}, {"transmit.rx_only", false}}));
    CHECK(!mcp.listen("receive", {{"radio.nr_strength", 2'000'000'000}}));  // no setting is ever like that
    CHECK(!mcp.listen("receive", {{"radio.rf_gain", -2'147'483'648}}));
    CHECK(!mcp.listen("receive", {{"radio.zoom", "all of it"}}));
    CHECK(!mcp.listen("receive", {{"radio.pre", 1}}));
    rest(300ms);
    // Any touch ends it, and what it still does doesn't move the person's dial.
    CHECK(b.display.listen("touched"));
    CHECK_EQ(b.display.state("hz"), 14'200'000);
    CHECK(b.display.state("borrowed").is_null());
    CHECK(until([&] { return b.chip.word(5) == 1 && b.chip.word(14) == 30; }, 500ms));
    CHECK(!mcp.listen("tune", {{"hz", 7'074'000}}));
    CHECK(mcp.listen("give_back"));  // somebody was quicker, and that's no mistake
    {
        App fax("Activity");
        CHECK(fax.listen("borrow", {{"why", "Fax"}, {"touch", "end"}}));
        CHECK(b.display.listen("touched"));
        CHECK(!fax.listen("tune", {{"hz", 4'610'000}}));
        CHECK_EQ(b.display.state("hz"), 14'200'000);
    }
    CHECK(mcp.listen("borrow", {{"why", "again"}}));
    // An app a person opens goes before it, and not the other way round.
    App digital("Digital");
    CHECK(digital.listen("borrow", {{"why", "FT8"}}));
    CHECK(!mcp.listen("borrow", {{"why", "me"}}));
    CHECK(!mcp.listen("tune", {{"hz", 7'074'000}}));
    App weather("Activity");
    CHECK(!weather.listen("borrow", {{"why", "Volmet"}}));
    CHECK_EQ(b.display.state("borrowed")["by"], "digital");
    CHECK(until([&] { return b.display.may(); }, 5000ms));
}

// What a borrower sends ends with its loan, also when it says itself that the radio may stay where it is.
void a_loan_ends_while_it_sends() {
    Bench b;
    App digital("Digital");
    for (const bool stay : {false, true}) {
        CHECK(digital.listen("borrow", {{"why", "FT8"}, {"touch", "end"}}));
        CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
        CHECK(digital.listen("give_back", {{"stay", stay}}));
        CHECK(until([&] { return b.quiet(); }, 300ms));
        CHECK(b.display.look("stopped")["why"].is_null());  // it did that itself
        digital.sending = 0;
        CHECK(until([&] { return b.display.may(); }));
    }
    CHECK(digital.listen("borrow", {{"why", "FT8"}, {"touch", "end"}}));
    CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
    CHECK(b.display.listen("touched"));
    CHECK(until([&] { return b.quiet(); }, 300ms));
    CHECK_EQ(b.display.look("stopped")["why"], "Someone is at the radio.");
}

void a_borrower_crashes() {
    Bench b;
    {
        App weather("Activity");
        CHECK(weather.listen("borrow", {{"why", "Fax"}, {"vfo", "B"}, {"speaker", false}}));
        CHECK(weather.listen("tune", {{"hz", 4'610'000}, {"mode", "usb"}}));
        CHECK(weather.listen("filter", {{"preset", 3}}));
        CHECK(
            until([&] { return b.chip.word(13) == 1 && b.chip.word(7) == 4'610'000 && b.chip.word(14) == 0; },
                  500ms));
        b.set({{"radio.volume", 41}});
    }
    CHECK(until([&] { return b.chip.word(13) == 0 && b.chip.word(7) == 7'100'000 && b.chip.word(14) == 41; },
                1000ms));
    CHECK_EQ(b.display.state("preset"), 1);
    CHECK(b.display.may());  // it hadn't asked for no sending, so there is no lock
}

// What somebody else sends meanwhile may not go on, on the frequency the radio goes back to.
void a_borrower_crashes_under_a_message() {
    Bench b;
    App sound("Sound");
    uint64_t id = 0;
    {
        App digital("Digital");
        CHECK(digital.listen("borrow", {{"why", "FT8"}}));
        CHECK(digital.listen("tune", {{"hz", 14'074'000}, {"mode", "usb-d"}}));
        id = sound.start("message", "linux");
        CHECK(id && until([&] { return b.pressed() == linux_sound; }));
    }
    CHECK(until([&] { return b.quiet(); }, 500ms));
    CHECK_EQ(b.display.look("stopped")["id"], id);
    CHECK(until([&] { return b.chip.word(1) == 14'200'000; }, 1000ms));
}

// The web server hangs, or the phone is gone and it doesn't notice. What the page sends ends, and also what
// another service sends for it, or would begin later.
void control_ends_by_itself() {
    Bench b({{"web.transmit", "home"}});
    const auto in_control = [&] { return b.display.state("control")["who"] == "web"; };
    {
        App crashes("Web");
        CHECK(crashes.listen("take_control", {{"name", "Phone"}, {"hold_ms", 3000}}));
        CHECK(in_control());
    }
    CHECK(until([&] { return !in_control(); }, 500ms));
    App web("Web"), sound("Sound");
    const json phone{{"name", "Phone"}, {"hold_ms", 900}};
    CHECK(web.listen("take_control", phone));
    for (int i = 0; i < 6; ++i) {
        rest(250ms);
        CHECK(web.listen("hold_control", {{"hold_ms", 900}}));
    }
    CHECK(in_control());
    const uint64_t id = sound.start(
        {{"why", "message"}, {"sound", "linux"}, {"user", "ox62-web"}, {"name", "Phone"}, {"at_most_s", 60}});
    CHECK(id && until([&] { return b.pressed() == linux_sound; }, 500ms));
    CHECK(until([&] { return b.quiet(); }, 1000ms));
    CHECK(!in_control());
    CHECK_EQ(b.display.look("stopped")["why"], "The connection dropped, so the radio stopped.");
    // A late one doesn't bring it back.
    CHECK(!web.listen("hold_control", {{"hold_ms", 900}}));
    CHECK(!in_control());

    // Without a word about it, or with too much, it doesn't last either.
    CHECK(web.listen("take_control", phone));
    web.radio.wait(Door::listen, "take_control", {{"name", "Phone"}});
    hang(1100ms);
    CHECK(!in_control());
    CHECK(web.listen("take_control", {{"name", "Phone"}, {"hold_ms", 1'000'000}}));
    hang(2000ms);
    CHECK(in_control());
    CHECK(until([&] { return !in_control(); }, 1500ms));

    // A hand at the radio took it. What was on its way then doesn't take it out of that hand.
    CHECK(web.listen("take_control", phone));
    CHECK(b.display.listen("touched"));
    CHECK(!web.listen("hold_control", {{"hold_ms", 900}}));
    CHECK(!in_control());
    // Neither does somebody else's page, or somebody who isn't the web server.
    CHECK(web.listen("take_control", phone));
    CHECK(!web.listen("hold_control", {{"name", "Tablet"}}));
    CHECK(!b.display.listen("hold_control", {{"hold_ms", 900}}));
}

void control_and_lock() {
    Bench b;
    CHECK(!b.display.listen("take_control", {{"name", "Phone"}}));
    {
        App web("Web");
        CHECK(!web.listen("touched"));
        CHECK(web.listen("take_control", {{"name", "Phone"}}));
        CHECK_EQ(b.display.state("control")["name"], "Phone");
    }
    CHECK(until([&] { return b.display.state("control")["who"] == "radio"; }));
    CHECK(b.display.listen("lock", {{"on", true}}));
    CHECK(!b.display.listen("nudge", {{"clicks", 1}}));
    App web("Web");
    CHECK(web.listen("nudge", {{"clicks", 1}}));  // the knobs are locked, not the page
    CHECK(b.display.listen("lock", {{"on", false}}));
    CHECK(b.display.listen("nudge", {{"clicks", 1}}));
}

void where_you_left_it() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 10'120'000}, {"mode", "cw"}}));
    CHECK(b.display.listen("filter", {{"preset", 3}}));
    CHECK(until([&] { return b.others.place()["vfos"]["A"]["hz"] == 10'120'000; }));
    CHECK(until([&] { return b.others.place()["filters"]["morse"]["preset"] == 3; }));
    CHECK_EQ(b.others.place()["chip_bands"].size(), 11u);
    // Tuning isn't a write at every click.
    const int before = b.others.places;
    for (int i = 0; i < 50; ++i) b.display.listen("nudge", {{"clicks", 1}});
    rest(500ms);
    CHECK(b.others.places - before <= 4);
    const int64_t hz = b.display.state("hz");
    b.radio.end(SIGKILL);
    b.chip.forget();
    const size_t from = b.chip.count();
    b.radio.start();
    CHECK(until([&] { return b.display.state("hz") == hz; }, 8000ms));
    CHECK_EQ(b.display.state("mode"), "cw");
    CHECK(until([&] { return b.chip.word(1) == static_cast<uint32_t>(hz); }));
    // The first thing the chip hears is already right.
    for (const auto& events = b.chip.events();
         const auto& e : std::vector(events.begin() + static_cast<long>(from), events.end()))
        if (e.kind == 'W') {
            CHECK_EQ(e.data.size(), 216u);
            CHECK_EQ(e.data[4] | e.data[5] << 8 | e.data[6] << 16, hz & 0xffffff);
            break;
        }
}

// RX only shuts the chip's own table, and the chip keeps that while only this program starts again. What
// Xiegu had there must not be lost for it.
void the_factorys_bands_come_back() {
    Bench b({{"transmit.rx_only", true}});
    CHECK(until([&] { return b.chip.table() == chip::BandTable{}; }, for_the_table));
    rest(500ms);
    b.radio.end(SIGKILL);
    b.radio.start();
    CHECK(until([&] { return b.display.look("chip")["answering"] == true; }, 8000ms));
    b.set({{"transmit.rx_only", false}});
    CHECK(until([&] { return b.chip.table() == chip::table_of(chip::a_block()); }, for_the_table));
}

void switching_off() {
    Bench b;
    App digital("Digital");
    CHECK(digital.start("digital", "linux") && until([&] { return b.pressed() == linux_sound; }));
    b.chip.power_button = true;
    rest(600ms);
    CHECK_EQ(b.others.switched_off, 0);  // held for a second, so not by accident
    CHECK(until([&] { return b.others.switched_off == 1; }, 1500ms));
    CHECK(until([&] { return b.quiet(); }, 300ms));
    CHECK(!digital.start("digital", "linux"));
    rest(1300ms);
    CHECK_EQ(b.others.switched_off, 1);
}

// A short press is for the screen, and it's Display that makes it dark.
void a_short_press_of_the_power_button() {
    Bench b;
    const auto presses = [&] { return b.display.look("power_button")["presses"]; };
    CHECK_EQ(presses(), 0);
    const auto press = [&](Millis time) {
        b.chip.power_button = true;
        rest(time);
        b.chip.power_button = false;
        rest(200ms);
    };
    press(100ms);
    CHECK_EQ(presses(), 1);
    press(700ms);
    CHECK_EQ(presses(), 2);
    CHECK_EQ(b.others.switched_off, 0);
    press(1300ms);  // the long one switches off, and is nothing else
    CHECK_EQ(presses(), 2);
    CHECK_EQ(b.others.switched_off, 1);

    // The finger that switched it on is still there.
    b.radio.end(SIGTERM);
    b.chip.power_button = true;
    b.radio.start();
    CHECK(until([&] { return b.display.may(); }, for_the_table) || true);
    b.chip.power_button = false;
    rest(200ms);
    CHECK_EQ(presses(), 0);
}

// Each transmission has its line, and what was sent isn't in it.
void the_log() {
    Bench b;
    b.radio.end(SIGTERM);
    const std::string file = paths::run("radio.log");
    b.radio.start(file);
    CHECK(until([&] { return b.display.may(); }, for_the_table));
    const auto lines = [&] {
        std::ifstream in(file);
        std::vector<std::string> sent;
        for (std::string line; std::getline(in, line);)
            if (line.find("Sent ") != line.npos) sent.push_back(line.substr(line.find("Sent ")));
        return sent;
    };
    App digital("Digital");
    CHECK(digital.start({{"why", "digital"}, {"sound", "linux"}, {"name", "Sam's phone"}, {"watts", 3}}) ==
          0);
    CHECK(digital.start({{"why", "digital"}, {"sound", "linux"}, {"watts", 3}, {"shift_hz", 500}}) != 0);
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    rest(1500ms);
    CHECK(digital.send("stop", {{"id", std::exchange(digital.sending, 0)}}).ok);
    CHECK(until([&] { return lines().size() == 1; }));
    // '#' is any digit.
    const auto line_is = [&](size_t n, const std::string& what) {
        return std::ranges::equal(lines().at(n), "Sent 2###-##-## ##:##:## UTC, " + what,
                                  [](char c, char w) { return w == '#' ? c >= '0' && c <= '9' : c == w; });
    };
    CHECK(line_is(0, "1.# s: 14.2005 MHz usb, 3.0 W, SWR 1.0, by digital (digital)"));

    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.display.send("morse", {{"text", "SECRET"}, {"wpm", 30}}).ok; }));
    CHECK(until([&] { return lines().size() == 2; }, 8000ms));
    CHECK(line_is(1, "#.# s: 14.0200 MHz cw, 5.0 W, SWR 1.0, by radio (morse)"));
    b.chip.hand_mic = true;
    rest(300ms);
    b.chip.hand_mic = false;
    CHECK(until([&] { return lines().size() == 3; }));
    CHECK(lines().at(2).find("by the hand microphone, VOX or the key") != std::string::npos);

    // One right after the other is two.
    CHECK(b.display.listen("tune", {{"hz", 14'200'000}}));
    CHECK(until([&] { return digital.start("digital", "linux") != 0; }));
    CHECK(until([&] { return b.pressed() == linux_sound; }));
    rest(300ms);
    CHECK(digital.send("stop", {{"id", std::exchange(digital.sending, 0)}}).ok);
    CHECK(until([&] { return b.display.start("talk", "mic") != 0; }, 800ms));
    CHECK(until([&] { return b.pressed() == mic; }));
    rest(300ms);
    CHECK(b.display.send("stop", {{"id", std::exchange(b.display.sending, 0)}}).ok);
    CHECK(until([&] { return lines().size() == 5; }));
    CHECK(lines().at(3).ends_with("by digital (digital)") && lines().at(4).ends_with("by radio (talk)"));
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));

    // Also the one in which it ends.
    CHECK(until([&] { return b.display.send("morse", {{"text", "SECRET SECRET"}, {"wpm", 10}}).ok; }));
    CHECK(until([&] { return b.chip.key_down(); }));
    rest(500ms);
    b.radio.end(SIGTERM);
    CHECK_EQ(lines().size(), 6u);
    std::ifstream in(file);
    const std::string all((std::istreambuf_iterator<char>(in)), {});
    CHECK(all.find("SECRET") == std::string::npos && all.find("Sam") == std::string::npos);
}

void keys_on_the_hand_microphone() {
    Bench b;
    std::vector<json> heard;
    b.display.radio.follow("mic_key", [&](const json& v) { heard.push_back(v); });
    const auto run = [&](Millis time) {
        for (const auto end = std::chrono::steady_clock::now() + time;
             std::chrono::steady_clock::now() < end;)
            sd_event_run(b.display.loop.raw(), 5000);
    };
    run(200ms);
    heard.clear();
    b.chip.mic_key = 0x48;
    run(200ms);
    b.chip.mic_key = 0x44;  // straight to another
    run(200ms);
    b.chip.mic_key = 0;
    run(200ms);
    CHECK_EQ(json(heard).dump(),
             json::parse(R"([{"key":"f1","band":"","down":true},{"key":"f1","band":"","down":false},
        {"key":"f2","band":"","down":true},{"key":"f2","band":"","down":false}])")
                 .dump());
    // The same number has another band printed on it on each of the two microphones.
    const std::vector<std::tuple<uint32_t, std::string, std::string>> numbers{
        {0x19, "4", "40m"}, {0x61, "4", "30m"}, {0x1f, "dot", "10m"}, {0x22, "0", ""}};
    for (const auto& [code, key, band] : numbers) {
        heard.clear();
        b.chip.mic_key = code;
        run(200ms);
        CHECK(!heard.empty() && heard.back() == json({{"key", key}, {"band", band}, {"down", true}}));
    }
}

void the_updater() {
    Bench b;
    App system("Nobody");  // which makes it the user it runs as: root
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("sending").is_object(); }));
    CHECK(!system.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok);
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.display.start("talk", "mic") != 0; }));
    CHECK(until([&] { return b.pressed() == mic; }));
    CHECK(!b.display.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok);
    CHECK(system.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok);
    CHECK(b.quiet());
    CHECK_EQ(b.display.state("can_send"), "The radio's firmware is being updated.");
    CHECK(!b.display.start("talk", "mic"));
    rest(100ms);
    const size_t before = b.chip.told();
    b.set({{"radio.volume", 77}});
    rest(1200ms);
    CHECK_EQ(b.chip.told(), before);  // the chip is the updater's alone
    // Another firmware has another calibration. The copy of the old one may not take its place, and nobody
    // may think that it's spoiled.
    chip::Block other = b.chip.block();
    other[200] ^= 0x55;
    b.chip.replace_block(other);
    CHECK(system.radio.wait(Door::change, "firmware_mode", {{"on", false}}).ok);
    CHECK(until([&] { return b.display.may() && b.chip.word(14) == 77; }, 5000ms));
    CHECK(chip::same_factory(b.chip.block(), other));
}

// System crashes while it has the chip, once before it wrote anything and once when the chip is without its
// firmware. A chip that waits for it mustn't be reset.
void the_updater_crashes() {
    Bench b;
    const auto crashes = [&] {
        App system("Nobody");
        CHECK(system.radio.wait(Door::change, "firmware_mode", {{"on", true}}).ok);
        CHECK_EQ(b.display.look("chip")["updating"], true);
    };
    crashes();
    CHECK(until([&] { return b.display.may(); }, 5000ms));
    CHECK_EQ(b.display.look("chip")["updating"], false);

    b.chip.answers = b.chip.packets = false;
    const size_t from = b.chip.count();
    crashes();
    CHECK(until([&] { return b.display.look("chip")["updating"] == false; }));
    rest(6500ms);
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) CHECK(events[i].address != 204 || !events[i].data[0]);
    b.chip.answers = b.chip.packets = true;
    CHECK(until([&] { return b.display.may(); }, for_the_table));
}

// The same after a new start: System still knows that the chip has no firmware.
void a_chip_without_firmware() {
    Bench b;
    b.radio.end(SIGTERM);
    b.others.unfinished = true;
    b.chip.answers = b.chip.packets = false;
    const size_t from = b.chip.count();
    b.radio.start();
    CHECK(until([&] { return b.display.look("chip")["unfinished"] == true; }, 8000ms));
    rest(7000ms);
    const auto events = b.chip.events();
    for (size_t i = from; i < events.size(); ++i) CHECK(events[i].address != 204 || !events[i].data[0]);
}

// RX only shuts the chip's own list of bands. When the chip doesn't take that, its talk button still works.
// The X6100 looks much the same, and somebody may put the card in one.
void not_an_x6200() {
    Bench b;
    b.chip.x6100 = true;
    b.chip.packets = false;
    rest(1200ms);
    b.chip.packets = true;
    CHECK(until([&] { return b.display.look("chip")["firmware"] == "1.1.9"; }, 6000ms));
    CHECK_EQ(b.display.state("can_send"), json("This radio isn't an X6200, so nothing can be sent."));
    CHECK(!b.display.start("talk", "mic"));
    CHECK(!b.display.send("tune_atu").ok);
    b.chip.hand_mic = true;
    for (int i = 0; i < 10; ++i, rest(30ms)) CHECK_EQ(b.watts(), 0.0);
    b.chip.hand_mic = false;
}

void rx_only_that_the_chip_doesnt_take() {
    Bench b;
    b.chip.keeps_block = false;
    b.set({{"transmit.rx_only", true}});
    CHECK(until([&] { return b.watts() == 0; }, 500ms));
    CHECK(until([&] { return b.display.state("warning").is_string(); }, for_the_table));
    CHECK(b.display.state("warning").get<std::string>().starts_with("Unplug the hand microphone"));
    // The chip obeys its button, without power. RX only isn't what stops the knob then.
    b.chip.hand_mic = true;
    CHECK(until([&] { return b.display.state("sending").is_object(); }));
    CHECK_EQ(b.watts(), 0.0);
    CHECK_EQ(b.display.radio.wait(Door::listen, "tune", {{"hz", 14'205'000}}).error,
             "Let go of the talk button first.");
    b.chip.hand_mic = false;
    CHECK(until([&] { return b.display.state("sending").is_null(); }));
    b.set({{"transmit.rx_only", false}});
    CHECK(until([&] { return b.display.state("warning").is_null(); }));
}

// A plug with two poles holds it down for ever, and only a person can do something about that.
void the_key_is_held_down() {
    Bench b;
    CHECK(b.display.listen("tune", {{"hz", 14'020'000}}));
    CHECK(until([&] { return b.watts() == 5; }));
    b.chip.hand_mic = true;
    rest(9000ms);
    CHECK(b.display.state("warning").is_null());
    CHECK(until([&] { return b.display.state("warning") == "The Morse key is held down. Check its plug."; },
                2000ms));
    // It gets hot from that, and has less power however many other things there are to say.
    b.chip.too_hot = true;
    CHECK(until([&] { return b.watts() == 2.5; }, 500ms));
    b.chip.too_hot = false;
    b.chip.hand_mic = false;
    // Then the heat is what is left to say, for half a minute more: a_hot_transmitter sees the end of it.
    CHECK(until([&] { return b.display.state("warning") == "The radio is hot. Let it rest."; }));
    CHECK_EQ(b.watts(), 2.5);
}

// The last step, when all else has stopped. The chip was busy, and nobody comes after this.
void the_last_word_to_the_chip() {
    FakeChip chip(paths::run("last"));
    chip.answers = false;
    std::thread later([&] {
        hang(600ms);
        chip.answers = true;
    });
    const std::string run = "OX62_CHIP=" + chip.chip_path() + " " + OX62_CHIP_OFF + " ";
    CHECK(std::system((run + "poweroff").c_str()) == 0);
    later.join();
    CHECK(power_cut(chip));
    const size_t before = chip.count();
    CHECK(std::system((run + "reboot").c_str()) == 0);
    CHECK_EQ(chip.count(), before);
}

// System is just starting again when somebody holds the power button.
void system_comes_back() {
    Bench b(json::object(), true, false);
    b.chip.power_button = true;
    CHECK(until([&] { return !b.display.may(); }));
    b.chip.power_button = false;
    rest(500ms);
    App system("System");
    int asked = 0;
    system.me.change("switch_off", [&](const json&, const Caller&) -> json {
        ++asked;
        return nullptr;
    });
    CHECK(until(
        [&] {
            sd_event_run(system.loop.raw(), 5000);
            return asked == 1;
        },
        4000ms));
    CHECK(!power_cut(b.chip));
}

// System hangs or is gone, and somebody holds the power button.
void nobody_switches_it_off() {
    Bench b(json::object(), true, false);
    b.chip.power_button = true;
    const auto pressed = FakeChip::Clock::now();
    CHECK(until([&] { return !b.display.may(); }));
    b.chip.power_button = false;
    const auto cut = [&] { return power_cut(b.chip); };
    rest(15s);
    CHECK(!cut());
    CHECK(until(cut, 8000ms));
    CHECK(FakeChip::Clock::now() - pressed < 23s);
    CHECK(until([&] { return b.display.may(); }));  // the power is still there, so it's a radio again
}
}  // namespace

int main(int argc, char** argv) {
    // Each of these starts the program anew, so they run in nine parts at the same time.
    const std::vector<std::vector<void (*)()>> parts{
        {rx_only, without_settings, only_where_it_may, who_may, a_hold, the_sender_ends, radio_ends},
        {from_the_web_page, through_another_service, the_cables_sound, away_from_the_dial, the_chip_is_silent,
         it_never_starts, the_speaker, split},
        {while_borrowed, power, the_hand_microphone_wins, morse, the_tuner, nothing_to_listen_to_sends},
        {mcp_borrows, a_loan_ends_while_it_sends, a_borrower_crashes, a_borrower_crashes_under_a_message,
         control_and_lock, where_you_left_it, the_factorys_bands_come_back, switching_off,
         a_short_press_of_the_power_button, keys_on_the_hand_microphone, the_updater},
        {a_bad_antenna_in_morse, it_doesnt_stop, vox, an_app_ends_under_the_hand_microphone,
         no_other_band_while_sending, split_comes_on, a_spoiled_calibration, the_tuner_and_a_transverter},
        {radio_stands_still_in_a_dash, radio_stands_still_with_rx_only, no_antenna, relays_wait,
         a_hot_transmitter, a_warm_battery, control_ends_by_itself, the_updater_crashes},
        {rx_only_that_the_chip_doesnt_take, not_an_x6200, a_chip_without_firmware, the_key_is_held_down,
         the_last_word_to_the_chip, system_comes_back, nobody_switches_it_off},
        {what_ends_when_it_gets_hot, the_log},
        {a_lesson_ends_under_the_key, a_lesson_nobody_closed, radio_crashes_in_a_lesson,
         pressed_while_an_app_is_elsewhere, before_it_knows_where}};
    const size_t part = argc > 1 ? std::stoul(argv[1]) : 0;
    for (const auto test : parts.at(part)) {
        if (std::getenv("ONE") && test != parts[part][std::stoul(std::getenv("ONE"))]) continue;
        const int before = check_failures;
        test();
        if (check_failures != before)
            std::fprintf(stderr, "^ in the test before this line, part %zu\n", part);
    }
    return checks_failed();
}
