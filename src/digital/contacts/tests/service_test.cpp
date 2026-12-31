// This part inside Digital, with a pretend radio, Logbook and Stations: a press goes out as the right
// message, a contact is saved once, MCP can't do any of it, and nothing goes on by itself after a restart,
// another band or another mode. The order of a contact has its own tests.
#include <cstdio>

#include "air.hpp"

using namespace ox::digital;
using ox::json;

namespace {
void a_contact_in_ft8() {
    Table t;
    t.books.logbook.start();
    t.open("ft8");
    CHECK(t.display.look("exchange").is_null());
    CHECK_EQ(t.display.state("auto"), false);
    t.next_turn();
    t.hears("CQ Q9XYZ JO31", -7);
    t.hears("Q7DEF Q9NEW -03");
    t.hears("<...> Q5GHI/P RR73");
    CHECK(t.until(2000, [&] { return t.row("Q9NEW")["tag"] == "new"; }));
    const json row = t.row("Q9XYZ");
    CHECK_EQ(row["is"], "cq");
    CHECK_EQ(row["country"], "Testland");
    CHECK_EQ(row["placed_by"], "grid");
    CHECK_EQ(row["snr_db"], -7);
    CHECK(row["tag"].is_null());
    CHECK_EQ(t.row("Q9NEW")["placed_by"], "country");
    CHECK_EQ(t.display.send("answer", {{"id", 999}}), "That message isn't in the list any more.");
    CHECK_EQ(t.display.send("answer", {{"id", row["id"]}}), "");
    CHECK_EQ(t.display.look("exchange")["call"], "Q9XYZ");
    CHECK_EQ(t.display.look("exchange")["step"], "call");
    CHECK(t.until(4000, [&] { return t.was_sent("Q9XYZ Q0ABC IO91"); }));
    CHECK_EQ(t.display.state("doing"), "sending");
    t.next_turn();
    CHECK_EQ(t.display.state("doing"), "armed");
    t.next_turn();
    t.hears("Q0ABC Q9XYZ -11", -9);
    CHECK(t.until(3000, [&] { return t.was_sent("Q9XYZ Q0ABC R-09") || t.was_sent("Q9XYZ Q0ABC R-07"); }));
    t.next_turn();
    t.next_turn();
    CHECK(t.books.contacts.empty());
    t.hears("Q0ABC Q9XYZ RR73", -9);
    CHECK(t.until(3000, [&] { return t.books.contacts.size() == 1 && t.was_sent("Q9XYZ Q0ABC 73"); }));
    CHECK(t.until(1000, [&] { return t.was_told("Q9XYZ saved to Contacts."); }));
    const json& c = t.books.contacts.at(0);
    CHECK_EQ(c["call"], "Q9XYZ");
    CHECK_EQ(c["rst_rcvd"], "-11");
    CHECK(t.was_sent("Q9XYZ Q0ABC R" + c["rst_sent"].get<std::string>()));
    CHECK_EQ(c["gridsquare"], "JO31");
    CHECK_EQ(c["mode"], "FT8");
    CHECK_EQ(c["hz"], 14'075'500);
    CHECK_EQ(c["tx_pwr"], 5.0);
    CHECK(t.until(3000, [&] { return t.row("Q9XYZ")["tag"] == "worked"; }));
    CHECK(t.until(3000, [&] { return t.books.heard.size() >= 5; }));
    CHECK_EQ(t.books.heard[0]["call"], "Q9XYZ");
    CHECK_EQ(t.books.heard[0]["grid"], "JO31");
    CHECK_EQ(t.books.heard[0]["snr"], -7);
    CHECK_EQ(t.books.heard[0]["hz"], 14'075'000);
    // He may ask for the 73 once more, and then somebody else may send.
    CHECK(t.until(12'000, [&] { return t.display.state("doing") == "listening"; }));
    CHECK(t.display.look("exchange").is_null());
    CHECK_EQ(t.sent().size(), 3u);
    Person usb(t.loop, "Usb");
    CHECK_EQ(usb.send("call_cq"), "");
}

void auto_ends() {
    auto t = std::make_unique<Table>();
    t->books.logbook.start();
    CHECK_EQ(t->display.send("auto", {{"on", true}}), "Open Digital modes first.");
    t->open("ft8");
    Person mcp(t->loop, "Mcp");
    const std::string no = "MCP can't do this. It's for the person who uses the radio.";
    const auto on = [&] { return t->display.state("auto") == true; };
    const auto switch_on = [&] {
        CHECK_EQ(t->display.send("auto", {{"on", true}}), "");
        CHECK(on());
    };
    CHECK_EQ(mcp.send("auto", {{"on", true}}), no);
    CHECK_EQ(t->display.state("auto"), false);
    switch_on();
    CHECK_EQ(t->display.state("doing"), "armed");
    // It sees it, and changes nothing about it.
    CHECK_EQ(mcp.state("auto"), true);
    for (const char* action : {"auto", "call_cq", "answer", "stop", "message", "say", "heartbeat"})
        CHECK(!mcp.send(action, {{"on", false}, {"id", 1}, {"name", "cq"}, {"text", "x"}}).empty());
    for (const char* action : {"touched", "talk_to", "contact", "contact_save", "wording"})
        CHECK_EQ(mcp.ask(ox::Door::change, action, {{"call", "Q9XYZ"}, {"name", "cq"}, {"text", "x"}}), no);
    CHECK(!mcp.listen("open", {{"mode", "js8"}}).empty());
    CHECK(on());
    CHECK_EQ(t->display.ask(ox::Door::change, "touched"), "");

    CHECK_EQ(t->display.send("auto", {{"on", false}}), "");
    CHECK(!on());
    CHECK_EQ(t->display.state("doing"), "listening");
    switch_on();
    CHECK_EQ(t->display.send("stop"), "");
    CHECK(!on());
    switch_on();
    CHECK_EQ(t->display.listen("band", {{"by", 1}}), "");
    CHECK(t->until(2000, [&] { return !on(); }));
    CHECK_EQ(t->display.state("doing"), "listening");
    t->rest(300);
    switch_on();
    t->open("js8");
    CHECK(t->display.state("auto").is_null());
    CHECK_EQ(t->display.send("auto", {{"on", true}}), "This is for FT8, FT4 and FT2.");
    CHECK_EQ(t->display.state("doing"), "listening");
    t->open("ft8");
    CHECK(!on());
    switch_on();
    CHECK_EQ(t->display.listen("close"), "");
    t->open("ft8");
    CHECK(!on());
    // The service starts again, and knows nothing of it.
    switch_on();
    t->digital.reset();
    t->start();
    t->open("ft8");
    CHECK(!on());
    CHECK_EQ(t->sent().size(), 0u);
}

void auto_works() {
    Table t;
    t.open("ft8");
    CHECK_EQ(t.display.send("auto", {{"on", true}}), "");
    t.next_turn();
    t.hears("CQ Q9XYZ JO31");
    // Without the Logbook nobody knows who was contacted already, so nobody is called.
    t.next_turn();
    t.rest(300);
    CHECK(t.sent().empty());
    CHECK(t.display.look("exchange").is_null());
    t.books.logbook.start();
    t.next_turn();
    t.hears("CQ Q9XYZ JO31");
    CHECK(t.until(4000, [&] { return t.was_sent("Q9XYZ Q0ABC IO91"); }));
    CHECK_EQ(t.display.look("exchange")["call"], "Q9XYZ");
    // He answers somebody else, so nothing more is sent to him.
    t.next_turn();
    t.next_turn();
    t.hears("Q7DEF Q9XYZ -05");
    CHECK(t.until(500, [&] { return t.display.look("exchange").is_null(); }));
    t.next_turn();
    t.next_turn(0.6);
    CHECK_EQ(t.sent().size(), 1u);
    CHECK_EQ(t.display.state("auto"), true);
    CHECK(t.books.contacts.empty());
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

void typed_modes() {
    Table t;
    t.books.logbook.start();
    CHECK(t.display.look("contact").is_null());
    t.open("psk31");
    CHECK_EQ(t.display.look("contact")["can_save"], "Add their callsign first.");
    CHECK_EQ(t.display.look("wording")["likely"], "cq");
    CHECK_EQ(t.display.send("message", {{"name", "answer"}}), "Add their callsign first.");
    CHECK_EQ(t.display.state("doing"), "listening");
    CHECK_EQ(t.display.ask(ox::Door::change, "contact_save"), "Add their callsign first.");
    t.reads("CQ CQ CQ de Q9XYZ Q9XYZ pse k ", {"Q9XYZ"});
    CHECK_EQ(t.display.look("contact")["call"], "Q9XYZ");
    CHECK_EQ(t.display.look("contact")["sent"], "599");
    CHECK_EQ(t.display.look("wording")["likely"], "answer");
    CHECK_EQ(t.display.look("wording")["messages"][1]["sends"], "Q9XYZ Q9XYZ de Q0ABC Q0ABC Q0ABC kn");
    CHECK_EQ(t.display.send("message", {{"name", "answer"}}), "");
    // One after the other, and what can't be sent doesn't cut what is going out.
    CHECK_EQ(t.display.send("say", {{"text", "hi  "}}), "");
    CHECK_EQ(t.display.send("message", {{"name", "smoke"}}), "There is no message with that name.");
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
    CHECK_EQ(t.display.send("message", {{"name", "goodbye"}}), "");
    CHECK(t.until(3000, [&] { return t.air->ended == 3; }));
    t.reads("Q0ABC de Q7DEF rst 449 449 kn ", {"Q7DEF"});
    CHECK_EQ(t.display.look("contact")["call"], "Q7DEF");
    CHECK_EQ(t.display.listen("close"), "");
    CHECK(t.until(1000, [&] { return t.was_told("Contact with Q7DEF wasn't saved."); }));
    CHECK(!t.was_told("Contact with Q9XYZ wasn't saved."));
    CHECK(t.until(4000, [&] { return t.settings.kept.contains("contacts.unsaved"); }));
    t.digital.reset();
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
}

void js8() {
    Table t;
    t.books.logbook.start();
    t.open("js8", "normal");
    CHECK_EQ(t.display.look("wording")["likely"], "snr");
    CHECK_EQ(t.display.look("wording")["messages"].size(), 7u);
    CHECK_EQ(t.display.send("message", {{"name", "snr"}, {"to", "Q9XYZ"}}), "Q9XYZ hasn't been heard yet.");
    t.next_turn();
    t.hears("Q9XYZ: @HB HEARTBEAT JO31", -14);
    CHECK_EQ(t.display.look("stations").size(), 1u);
    CHECK_EQ(t.display.look("stations")[0]["text"], "HB JO31");
    CHECK_EQ(t.display.send("heartbeat"), "");
    CHECK(t.until(4000, [&] { return t.was_sent("Q0ABC: HB IO91"); }));
    t.next_turn();
    t.next_turn();
    t.hears("Q9XYZ: Q0ABC HEARTBEAT SNR -16", -13);
    CHECK_EQ(t.display.look("stations")[0]["hears_you_db"], -16);
    CHECK_EQ(t.display.look("contact")["can_save"], "You can save it once they've sent you a report.");
    CHECK_EQ(t.display.send("message", {{"name", "snr"}, {"to", "Q9XYZ"}}), "");
    CHECK(t.until(4000, [&] { return t.was_sent("Q0ABC: Q9XYZ SNR -13"); }));
    t.next_turn();
    t.next_turn();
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
    CHECK_EQ(t.display.look("stations").size(), 1u);
    CHECK_EQ(t.display.listen("band", {{"by", 1}}), "");
    CHECK(t.until(1000, [&] { return t.display.look("stations").empty(); }));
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
            const json args{{"id", x},   {"on", x},   {"text", x},     {"to", x},   {"name", x},
                            {"call", x}, {"sent", x}, {"received", x}, {"grid", x}, {"user", x}};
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
    const std::vector<std::pair<std::string, void (*)()>> all{
        {"a_contact_in_ft8", a_contact_in_ft8},
        {"auto_ends", auto_ends},
        {"auto_works", auto_works},
        {"the_logbook_is_away", the_logbook_is_away},
        {"typed_modes", typed_modes},
        {"own_wording_and_stop", own_wording_and_stop},
        {"js8", js8},
        {"pictures", pictures},
        {"nonsense", nonsense},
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
