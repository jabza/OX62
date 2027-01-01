// Typed modes, JS8 and SSTV inside Digital, with a pretend radio, Logbook and Stations: what goes out after a
// press, the page for the contact, and saving it. Pages, messages and JS8's parts have their own tests.
#include <chrono>
#include <thread>

#include "air.hpp"

using namespace ox::digital;
using ox::json;

namespace {
void typed_modes() {
    Table t;
    t.books.logbook.start();
    CHECK(t.display.look("contact").is_null());
    t.open("psk31");
    CHECK_EQ(t.display.look("contact")["can_save"], "Add their callsign first.");
    CHECK_EQ(t.display.look("wording")["likely"], "cq");
    CHECK_EQ(t.display.send("message", {{"which", "answer"}}), "Add their callsign first.");
    CHECK_EQ(t.display.state("doing"), "listening");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "Add their callsign first.");
    t.reads("CQ CQ CQ de Q9XYZ Q9XYZ pse k ", {"Q9XYZ"});
    CHECK_EQ(t.display.look("contact")["call"], "Q9XYZ");
    CHECK_EQ(t.display.look("contact")["sent"], "599");
    CHECK_EQ(t.display.look("wording")["likely"], "answer");
    CHECK_EQ(t.display.look("wording")["messages"][1]["sends"], "Q9XYZ Q9XYZ de Q0ABC Q0ABC Q0ABC kn");
    CHECK_EQ(t.display.send("message", {{"which", "answer"}}), "");
    // One after the other, and what can't be sent doesn't cut what is going out.
    CHECK_EQ(t.display.send("say", {{"text", "hi  "}}), "");
    CHECK_EQ(t.display.send("message", {{"which", "smoke"}}), "There is no message with that name.");
    CHECK_EQ(t.display.send("say", {{"text", " "}}), "There is nothing to send.");
    CHECK(t.until(4000, [&] { return t.air->ended == 2; }));
    CHECK_EQ(t.sent().size(), 2u);
    CHECK(t.sent() == (std::vector<std::string>{"Q9XYZ Q9XYZ de Q0ABC Q0ABC Q0ABC kn", "hi"}));
    CHECK(t.until(500, [&] { return t.display.state("doing") == "listening"; }));
    CHECK_EQ(t.display.look("wording")["likely"], "report");
    CHECK_EQ(t.display.look("contact")["can_save"], "You can save it once they've sent you a report.");

    t.reads("Q0ABC de Q9XYZ gm, ur rst 589 589, name Karl, loc JO31 kn ", {"Q9XYZ"});
    const json page = t.display.look("contact");
    CHECK(page["can_save"].is_null());
    CHECK_EQ(page["received"], "589");
    CHECK_EQ(page["mode"], "PSK31");
    CHECK_EQ(page["country"], "Testland");
    CHECK(page["km"].is_number() && page["before"].is_null());
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK(t.until(2000, [&] { return t.was_told("In your Logbook: Q9XYZ, Karl, 599 sent, 589 received"); }));
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "That contact is saved already.");
    CHECK_EQ(t.books.contacts.size(), 1u);
    CHECK(t.books.contacts.at(0)["at"].get<double>() > 1'000'000);
    CHECK_EQ(t.display.ask(ox::Door::change, "contact", {{"name", "Karla"}}), "");
    CHECK(t.until(2000, [&] { return t.books.contacts.at(0)["name"] == "Karla"; }));

    // The next one, whose contact is forgotten.
    CHECK_EQ(t.display.send("message", {{"which", "goodbye"}}), "");
    CHECK(t.until(3000, [&] { return t.air->ended == 3; }));
    t.reads("Q0ABC de Q7DEF rst 449 449 kn ", {"Q7DEF"});
    CHECK_EQ(t.display.look("contact")["call"], "Q7DEF");
    CHECK_EQ(t.display.listen("close"), "");
    CHECK(t.until(1000, [&] { return t.was_told("Contact with Q7DEF wasn't saved."); }));
    CHECK(!t.was_told("Contact with Q9XYZ wasn't saved."));
    CHECK(t.until(4000, [&] { return t.settings.kept.contains("contacts.unsaved"); }));
    t.start();
    t.open("psk31");
    CHECK_EQ(t.display.look("contact")["call"], "Q7DEF");
    CHECK(t.display.look("contact")["can_save"].is_null());
    t.books.refuses = "The Logbook is full.";
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK(t.until(2000,
                  [&] { return t.was_told("The contact with Q7DEF wasn't saved. The Logbook is full."); }));
    CHECK(t.display.look("contact")["can_save"].is_null());
    t.books.refuses.clear();
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK(t.until(2000, [&] { return t.books.contacts.size() == 2; }));
    CHECK_EQ(t.books.contacts.back()["call"], "Q7DEF");
    // Whom you had before.
    CHECK_EQ(t.display.ask(ox::Door::change, "talk_to", {{"call", "q9xyz"}}), "");
    CHECK(t.until(2000, [&] { return !t.display.look("contact")["before"].is_null(); }));
    CHECK_EQ(t.display.look("contact")["before"]["mode"], "PSK31");
}

void own_wording_and_stop() {
    Table t;
    t.open("psk31");
    CHECK_EQ(t.display.ask(ox::Door::change, "wording", {{"name", "cq"}, {"text", "CQ de {MY} {NAME}"}}), "");
    CHECK_EQ(t.display.look("wording")["messages"][0]["sends"], "CQ de Q0ABC Ada");
    CHECK_EQ(t.display.ask(ox::Door::change, "wording", {{"name", "smoke"}, {"text", "x"}}),
             "There is no message with that name.");
    CHECK_EQ(t.display.ask(ox::Door::change, "wording", {{"name", "cq"}, {"text", std::string(300, 'x')}}),
             "One message has at most 200 characters.");
    CHECK_EQ(t.display.send("call_cq"), "");
    for (int i = 0; i < 5; ++i) CHECK_EQ(t.display.send("say", {{"text", "more"}}), "");
    CHECK_EQ(t.display.send("say", {{"text", "more"}}), "Wait until the last one is out.");
    CHECK(t.until(2000, [&] { return t.sent().size() == 1; }));
    CHECK_EQ(t.sent()[0], "CQ de Q0ABC Ada");
    CHECK_EQ(t.display.send("stop"), "");
    t.rest(800);
    CHECK_EQ(t.sent().size(), 1u);
    CHECK_EQ(t.display.state("doing"), "listening");
    CHECK_EQ(t.display.ask(ox::Door::change, "wording", {{"name", "cq"}, {"text", ""}}), "");
    CHECK_EQ(t.display.look("wording")["messages"][0]["text"], "CQ CQ CQ de {MY} {MY} {MY} pse k");
    // From a web page: `name` is the device there, and not the message.
    Person web(t.loop, "Web");
    t.radio.set({{"control", {{"who", "web"}, {"name", "Phone"}}}});
    t.rest(50);
    CHECK_EQ(web.send("message", {{"which", "cq"}, {"name", "Phone"}}), "");
    CHECK(t.until(3000, [&] { return t.sent().size() == 2; }));
}

// Somebody turns the dial while messages wait for their turn. None of them goes out there.
void the_dial_turns_under_what_waits() {
    Table t;
    t.open("js8", "normal");
    t.next_turn(1.2);
    CHECK_EQ(t.display.send("heartbeat"), "");
    CHECK_EQ(t.display.send("say", {{"text", "more"}}), "");
    CHECK_EQ(t.display.state("doing"), "armed");
    t.radio.set({{"hz", 14'075'000}});
    t.rest(5000);
    CHECK_EQ(t.radio.count("start"), 0);
    CHECK_EQ(t.display.state("doing"), "listening");
    CHECK_EQ(t.display.send("say", {{"text", "here"}}), "");
    CHECK(t.until(5000, [&] { return !t.sent().empty(); }));
    CHECK_EQ(t.all_sent(), "Q0ABC: here");
}

// The computer hangs at the start of its turn, twice. It's tried again once, and not for minutes.
void late_twice() {
    Table t;
    t.open("js8", "normal");
    t.next_turn(1.2);
    CHECK_EQ(t.display.send("heartbeat"), "");
    for (const int hangs_ms : {2100, 1900}) {
        t.rest(100);
        CHECK_EQ(t.display.state("doing"), "armed");
        std::this_thread::sleep_for(std::chrono::milliseconds(hangs_ms));  // up to 1.4 s after it began
    }
    t.rest(4000);
    CHECK_EQ(t.radio.count("start"), 0);
    CHECK_EQ(t.display.state("doing"), "listening");
}

// The contact is complete, and the Logbook is just restarting.
void the_logbook_is_away() {
    Table t;
    t.open("psk31");
    t.reads("Q0ABC de Q9XYZ ur rst 589 589 kn ", {"Q9XYZ"});
    CHECK(t.until(1000, [&] { return t.display.look("contact")["call"] == "Q9XYZ"; }));
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    t.rest(300);
    CHECK_EQ(t.display.look("contact")["saved"], false);
    CHECK_EQ(t.display.look("contact")["can_save"], "That contact is saved already.");
    t.books.logbook.start();
    CHECK(t.until(8000, [&] { return t.display.look("contact")["saved"] == true; }));
    t.rest(300);
    CHECK_EQ(t.books.contacts.size(), 1u);
}

void js8() {
    Table t;
    t.books.logbook.start();
    t.open("js8", "normal");
    CHECK_EQ(t.display.look("wording")["likely"], "snr");
    CHECK_EQ(t.display.look("wording")["messages"].size(), 7u);
    CHECK_EQ(t.display.send("message", {{"which", "snr"}, {"to", "Q9XYZ"}}), "Q9XYZ hasn't been heard yet.");
    t.next_turn();
    t.hears("Q9XYZ: @HB HEARTBEAT JO31", -14);
    CHECK_EQ(t.display.look("stations").size(), 1u);
    CHECK_EQ(t.display.look("stations")[0]["text"], "HB JO31");
    CHECK_EQ(t.display.send("heartbeat"), "");
    CHECK(t.until(4000, [&] { return t.was_sent("Q0ABC: HB IO91"); }));
    t.next_heard();
    t.hears("Q9XYZ: Q0ABC HEARTBEAT SNR -16", -13);
    CHECK_EQ(t.display.look("stations")[0]["hears_you_db"], -16);
    t.hears("Q7DEF: Q0ABC HEARTBEAT SNR -10");
    CHECK_EQ(t.display.look("contact")["call"], "Q9XYZ");  // a program answered, and nobody else
    CHECK(t.display.look("contact")["received"].is_null());
    CHECK_EQ(t.display.send("message", {{"which", "snr"}, {"to", "Q9XYZ"}}), "");
    CHECK(t.until(4000, [&] { return t.was_sent("Q0ABC: Q9XYZ SNR -13"); }));
    t.next_heard();
    t.hears("Q9XYZ: Q0ABC SNR -15", -10);
    CHECK(t.display.look("contact")["can_save"].is_null());
    CHECK_EQ(t.display.look("contact")["sent"], "-13");
    CHECK_EQ(t.display.look("contact")["received"], "-15");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK(t.until(2000, [&] { return t.books.contacts.size() == 1; }));
    CHECK_EQ(t.books.contacts.at(0)["mode"], "JS8");
    CHECK_EQ(t.books.contacts.at(0)["rst_sent"], "-13");
    CHECK_EQ(t.display.send("say", {{"text", "nice to meet you"}, {"to", "Q9XYZ"}}), "");
    CHECK(t.until(9000, [&] { return t.air->ended == 3; }));
    CHECK_EQ(t.display.look("messages").back()["text"], "Q9XYZ nice to meet you");
    CHECK_EQ(t.display.look("messages").back()["complete"], true);
    CHECK_EQ(t.display.look("messages").back()["is"], "yours");
    // Another speed has the same people, another band hasn't.
    t.open("js8", "fast");
    CHECK_EQ(t.display.look("stations").size(), 2u);
    // Tuned to where it is already, nobody is forgotten.
    CHECK_EQ(t.display.listen("tune", {{"hz", t.display.state("hz")}}), "");
    t.rest(200);
    CHECK_EQ(t.display.look("stations").size(), 2u);
    CHECK_EQ(t.display.listen("band", {{"by", 1}}), "");
    CHECK(t.until(1000, [&] { return t.display.look("stations").empty(); }));
    t.next_turn();
    t.hears("Q7DEF: @HB HEARTBEAT JO31");
    t.open("js8", "normal");
    CHECK_EQ(t.display.look("stations").size(), 1u);
}

void pictures() {
    Table t;
    t.books.logbook.start();
    t.open("sstv");
    CHECK(t.display.look("wording")["messages"].empty());
    CHECK_EQ(t.display.send("say", {{"text", "x"}}), "This is for JS8, RTTY, PSK and Olivia.");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact", {{"call", "Q9XYZ"}}), "");
    CHECK_EQ(t.display.look("contact")["sent"], "595");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact", {{"received", "585"}}), "");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "");
    CHECK(t.until(2000, [&] { return t.books.contacts.size() == 1; }));
    CHECK_EQ(t.books.contacts.at(0)["mode"], "SSTV");
    CHECK_EQ(t.books.contacts.at(0)["rst_sent"], "595");
}

// Whatever an action is given, the service is still there.
void nonsense() {
    Table t;
    t.books.logbook.start();
    for (const char* mode : {"ft8", "js8", "psk31"}) {
        t.open(mode);
        for (const json& x : {json(), json(-1), json(1e300), json("\xff"), json::array({1}), json(true)}) {
            const json args{{"id", x},    {"on", x},   {"text", x}, {"to", x},       {"name", x},
                            {"which", x}, {"call", x}, {"sent", x}, {"received", x}, {"grid", x}};
            for (const char* action : {"answer", "auto", "say", "message"}) t.display.send(action, args);
            for (const char* action : {"wording", "talk_to", "contact", "contact_save"})
                t.display.ask(ox::Door::change, action, args);
        }
        Row row;
        row.snr_db = -1e30F;
        row.text = std::string(3000, 'x') + " \xff\xfe {TO} <>";
        t.air->finds.row(row);
        t.reads("\xff de \x01 rst ", {"\xff"});
        t.display.send("stop");
    }
    CHECK_EQ(t.display.state("mode"), "psk31");
}
}  // namespace

int main(int argc, char** argv) {
    return run_all({{"typed_modes", typed_modes},
                    {"own_wording_and_stop", own_wording_and_stop},
                    {"the_dial_turns_under_what_waits", the_dial_turns_under_what_waits},
                    {"late_twice", late_twice},
                    {"the_logbook_is_away", the_logbook_is_away},
                    {"js8", js8},
                    {"pictures", pictures},
                    {"nonsense", nonsense}},
                   argc, argv);
}
