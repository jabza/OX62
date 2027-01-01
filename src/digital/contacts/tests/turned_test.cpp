// FT8 inside Digital, with a pretend radio, Logbook and Stations: a press goes out as the right messages, the
// contact is saved once, and Auto doesn't go on after a restart, on another band or in another mode. MCP sees
// it, and that is all. The order of a contact has its own tests.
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
    CHECK(t.until(1500, [&] { return t.display.state("doing") == "armed"; }));
    t.next_heard();
    t.hears("Q0ABC Q9XYZ -11", -9);
    CHECK(t.until(3000, [&] { return t.was_sent("Q9XYZ Q0ABC R-09") || t.was_sent("Q9XYZ Q0ABC R-07"); }));
    t.next_heard();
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
    CHECK_EQ(t.all_sent(), "Q9XYZ Q0ABC IO91 | Q9XYZ Q0ABC R-09 | Q9XYZ Q0ABC 73");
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
        CHECK(!mcp.send(action, {{"on", false}, {"id", 1}, {"which", "cq"}, {"text", "x"}}).empty());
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
    CHECK(!t->was_told("Auto is off, because the band has changed."));
    CHECK_EQ(t->display.listen("band", {{"by", 1}}), "");
    CHECK(t->until(2000, [&] { return !on(); }));
    CHECK(t->until(2000, [&] { return t->was_told("Auto is off, because the band has changed."); }));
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
    t.next_heard();
    t.hears("Q7DEF Q9XYZ -05");
    CHECK(t.until(500, [&] { return t.display.look("exchange").is_null(); }));
    t.next_turn();
    t.next_turn(0.6);
    CHECK_EQ(t.all_sent(), "Q9XYZ Q0ABC IO91");
    CHECK_EQ(t.display.state("auto"), true);
    CHECK(t.books.contacts.empty());
}
}  // namespace

int main(int argc, char** argv) {
    return run_all(
        {{"a_contact_in_ft8", a_contact_in_ft8}, {"auto_ends", auto_ends}, {"auto_works", auto_works}}, argc,
        argv);
}
