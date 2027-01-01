// The whole service with a real PipeWire, a pretend radio and a station on its band: reading on the main
// screen, and Chat.
#include <algorithm>
#include <cmath>

#include "pretend.hpp"

using namespace ox::morse;
using ox::json;

namespace {
constexpr int64_t dial = 14'020'000;
constexpr const char* calling = "CQ CQ DE Q1ABC Q1ABC K";

json say(const std::string& text) {
    return {{"text", text}};
}

struct Chatting : Bench {
    explicit Chatting(const json& kept = nullptr) : Bench(kept) {
        CHECK_EQ(display.listen("chat_open"), "");
        CHECK(is("chat", "can_send", nullptr));
        CHECK(until(1000, [&] { return radio.state["borrowed"].is_object(); }));
        rest(1050);  // the first second sends nothing
    }
    // A station begins, above_hz over the dial. Nobody answers at once, and what comes in the first third of
    // a second after a turn of the dial or a message of ours is still from before.
    void begins(const std::string& text, double above_hz, double wpm = 30) {
        rest(700);
        radio.band.station(text, wpm, above_hz);
    }
    // And is heard to its end.
    void hear(const std::string& text, double above_hz, double wpm = 30) {
        begins(text, above_hz, wpm);
        CHECK(until(40'000, [&] { return radio.band.station_done(); }));
        rest(4500);  // the reader is behind, and waits for the pause
        const std::string all = lines();
        if (!CHECK(all.ends_with(text + "|"))) std::fprintf(stderr, "  it's %s\n", all.c_str());
    }
    bool sent(const std::string& text, int limit_ms = 4000) {
        const int before = radio.id;
        return CHECK(until(limit_ms, [&] { return radio.id != before || radio.text == text; })) &&
               CHECK_EQ(radio.text, text) &&
               CHECK(until(limit_ms, [&] { return radio.state["sending"].is_null(); })) &&
               is("chat", "sending", nullptr);
    }
};

// ---- What may begin a transmission

void who_may_what() {
    Bench b;
    Person mcp(b.loop, "Mcp"), web(b.loop, "Web");
    CHECK_EQ(b.display.send("say", say("TEST")), "Open Chat first.");
    CHECK_EQ(b.display.change("contact_save"), "Open Chat first.");
    for (const char* action : {"chat_open", "chat_close"}) CHECK(mcp.listen(action) != "");
    CHECK_EQ(b.look("chat", "open"), false);
    b.settings.values["me.call"] = "";
    b.settings.set({{"me.call", ""}});
    CHECK_EQ(b.display.listen("chat_open"), "");
    CHECK(b.until(1000, [&] { return b.radio.count("borrow") == 1; }));
    CHECK_EQ(b.radio.last("borrow")["why"], "Chat");
    CHECK_EQ(b.radio.last("borrow")["touch"], "share");
    CHECK_EQ(b.display.send("say", say("TEST")), "Add your callsign first, in Settings, System.");
    b.settings.set({{"me.call", "Q0ABC"}});
    CHECK(b.is("chat", "can_send", nullptr));
    CHECK_EQ(b.display.send("say", say("TEST")), "Chat has only just opened. Press again.");
    b.rest(1050);
    // Nothing of this is a message.
    const std::string long_one(65, 'E');
    for (const json& a : {say(""), say("   "), say(long_one), say("ÄÖÜ"), say("<AR>"), say("A\nB"),
                          say("{MY}"), json{{"text", 5}}, json::object(), json::array(), json("TEST")})
        CHECK(b.display.send("say", a) != "");
    for (const json& a : {json{{"n", 0}}, json{{"n", 6}}, json{{"n", -1}}, json{{"n", "1"}}, json::object()})
        CHECK(b.display.send("message", a) != "");
    CHECK_EQ(b.display.send("message", {{"n", 5}}), "This message is empty. Hold to type it.");
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "Tune to somebody first.");
    CHECK(mcp.send("say", say("TEST")) != "");
    CHECK(mcp.send("message", {{"n", 1}}) != "");
    CHECK(mcp.send("send_stop") != "");
    CHECK(b.display.send("say", {{"text", "TEST"}, {"user", "ox62-mcp"}}) != "");
    CHECK_EQ(web.send("say", say("TEST")), "Take control of the radio first.");
    b.radio.set({{"can_send", "RX only is on, so nothing can be sent."}});
    CHECK(b.is("chat", "can_send", "RX only is on, so nothing can be sent."));
    CHECK_EQ(b.display.send("say", say("TEST")), "RX only is on, so nothing can be sent.");
    b.radio.set({{"can_send", nullptr}, {"mode", "usb"}});
    CHECK(b.is("chat", "can_send", "The radio isn't in Morse."));
    CHECK_EQ(b.radio.count("morse"), 0);
    b.radio.set({{"mode", "cw"}});
    CHECK(b.is("chat", "can_send", nullptr));
    CHECK_EQ(b.display.send("say", say(" cq de q0abc k ")), "");
    CHECK(b.until(500, [&] { return b.radio.count("morse") == 1; }));
    CHECK_EQ(b.radio.text, "CQ DE Q0ABC K");
    CHECK_EQ(b.radio.last("morse")["hold_ms"], 900);
    // A second one waits, a third doesn't.
    CHECK_EQ(b.display.send("message", {{"n", 1}}), "");
    CHECK_EQ(b.display.send("say", say("TEST")), "Wait until the last one is out.");
    CHECK(b.until(3000, [&] { return b.radio.count("morse") == 2; }));
    CHECK_EQ(b.radio.text, "CQ CQ DE Q0ABC K");
    CHECK(b.is("chat", "doing", "listening"));
    CHECK_EQ(b.lines(), ">CQ DE Q0ABC K|>CQ CQ DE Q0ABC K|");
    CHECK_EQ(b.radio.count("tune"), 0);
    // A name that looks like a place for one.
    b.settings.set({{"me.name", "{NAME}"}});
    b.others.messages[4]["text"] = "OP {NAME} {NAME} RST {RST}";
    b.others.sound.changed("messages", b.others.messages);
    b.rest(100);
    CHECK_EQ(b.display.send("message", {{"n", 5}}), "");
    CHECK(b.until(3000, [&] { return b.radio.count("morse") == 3; }));
    CHECK_EQ(b.radio.text, "OP {NAME} {NAME} RST 599");
}

// Letter by letter, and everything that ends it early.
void what_ends_it() {
    Chatting b;
    b.radio.letter_ms = 100;
    CHECK_EQ(b.display.send("say", say("PARIS PARIS PARIS PARIS")), "");
    CHECK(b.until(1000, [&] { return b.look("chat", "sending").is_object(); }));
    CHECK_EQ(b.look("chat", "sending")["text"], "PARIS PARIS PARIS PARIS");
    CHECK(b.until(2000, [&] { return b.look("chat", "sending")["done"] == 7; }));
    CHECK(b.lines("reading").starts_with(">PARIS P"));
    CHECK_EQ(b.look("chat", "doing"), "sending");
    CHECK(b.look("reading", "live"));
    // Somebody touches the key: that one ends, and the one that waits never begins.
    CHECK_EQ(b.display.send("say", say("TEST")), "");
    b.radio.stop("You keyed by hand, so the message stopped.");
    CHECK(b.until(1000, [&] { return b.news() == "You keyed by hand, so the message stopped."; }));
    CHECK(b.is("chat", "sending", nullptr));
    b.rest(300);
    CHECK_EQ(b.radio.count("morse"), 1);

    CHECK_EQ(b.display.send("say", say("PARIS PARIS PARIS PARIS")), "");
    CHECK(b.until(1000, [&] { return b.look("chat", "sending").is_object(); }));
    CHECK_EQ(b.display.send("send_stop"), "");
    CHECK(b.until(300, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(b.is("chat", "sending", nullptr));

    const auto goes_out = [&] { return b.radio.state["sending"].is_object() && b.radio.sent > 2; };
    // A hand holds the key. The radio's own keying alone isn't one.
    b.rest(1500);
    CHECK_EQ(b.display.send("say", say("OOO PARIS PARIS PARIS PARIS PARIS PARIS PARIS")), "");
    b.radio.band.key("OOO PARIS", 18);
    b.rest(2500);
    CHECK(b.look("chat", "sending").is_object());
    b.radio.band.key("T", 3);
    CHECK(b.until(900, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK_EQ(b.news(), "You touched the key, so the message stopped.");
    CHECK(b.is("chat", "sending", nullptr));
    b.radio.band.key("", 18);
    b.rest(300);

    // Whoever pressed is gone.
    {
        Person other(b.loop, "Display2");
        CHECK_EQ(other.send("say", say("PARIS PARIS PARIS PARIS")), "");
        CHECK(b.until(1000, goes_out));
    }
    CHECK(b.until(300, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(b.news().starts_with("The screen that started it is gone"));

    // Stopped before Radio has said which one it is.
    const int stops = b.radio.count("stop");
    for (const char* action : {"say", "send_stop"})
        b.display.morse.send(action, say("PARIS PARIS PARIS PARIS"));
    b.rest(500);
    CHECK(b.radio.state["sending"].is_null());
    CHECK_EQ(b.radio.count("stop"), stops + 1);

    // Chat is closed.
    CHECK_EQ(b.display.send("say", say("PARIS PARIS PARIS PARIS")), "");
    CHECK(b.until(1000, goes_out));
    CHECK_EQ(b.display.listen("chat_close"), "");
    CHECK(b.until(300, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(b.until(500, [&] { return b.radio.state["borrowed"].is_null(); }));
    CHECK_EQ(b.radio.last("give_back")["stay"], false);

    b.display.listen("chat_open");
    b.rest(1100);
    // Turned to somebody else meanwhile: what waits was for where the radio was.
    CHECK_EQ(b.display.send("say", say("PARIS")), "");
    CHECK(b.until(1000, goes_out));
    CHECK_EQ(b.display.send("say", say("TEST")), "");
    const int so_far = b.radio.count("morse");
    b.radio.knob(b.radio.hz() + 2000);
    CHECK(b.until(1000, [&] { return b.radio.state["sending"].is_null(); }));
    b.rest(300);
    CHECK_EQ(b.radio.count("morse"), so_far);
    CHECK(b.is("chat", "sending", nullptr));

    // The service is gone: nobody renews it. The radio does the rest.
    CHECK_EQ(b.display.send("say", say("PARIS PARIS PARIS PARIS")), "");
    CHECK(b.until(1000, goes_out));
    b.stop();
    CHECK(b.until(1200, [&] { return b.radio.state["sending"].is_null(); }));
    CHECK(b.radio.ran_out);
}

// ---- Somebody calls, and is answered

void a_contact(const std::string& mode, int above) {
    Chatting b;
    b.radio.set({{"mode", mode}});
    b.begins(calling, above);
    CHECK(b.until(6000, [&] { return b.look("reading", "live"); }));
    CHECK(b.until(4000, [&] { return b.look("reading", "off_hz").is_number(); }));
    // The tone is lower when they are above you.
    const int off = b.look("reading", "off_hz").get<int>();
    CHECK(std::abs(off + above) < 15);
    CHECK_EQ(b.look("chat", "off_hz").get<int>() < 0, above > 0);
    CHECK(b.until(20'000, [&] { return b.radio.band.station_done(); }));
    b.rest(4500);
    CHECK_EQ(b.lines(), std::string(calling) + "|");
    const json from = b.look("chat", "from");
    CHECK(from.is_object() && from["call"] == "Q1ABC" && from["certain"] == true && from["how"] == "cq");
    CHECK(b.look("reading", "lines")[0]["calls"].size() == 2);
    CHECK_EQ(b.display.look("contact").at("call"), "Q1ABC");
    CHECK(b.display.look("contact").at("country") == "Testland");
    CHECK_EQ(b.look("chat", "heard_calls")[0]["call"], "Q1ABC");
    CHECK_EQ(b.look("chat", "can_save").is_string(), true);
    if (!CHECK(b.until(3000, [&] { return b.others.heard.size() == 1; }))) return;
    CHECK_EQ(b.others.heard[0]["mode"], "CW");
    CHECK_EQ(b.others.heard[0]["call"], "Q1ABC");

    // Onto their frequency first, and only then the answer.
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    CHECK(b.sent("Q1ABC DE Q0ABC Q0ABC K"));
    CHECK_EQ(b.radio.count("tune"), 1);
    CHECK(std::abs(b.radio.hz() - (dial + above)) <= 10);
    CHECK_EQ(b.radio.last("tune")["mode"], mode);
    CHECK(!b.radio.sent_while_moving);
    CHECK_EQ(b.display.look("contact").at("call"), "Q1ABC");

    // Their report. What they send is a bit off now, and the dial stays.
    b.hear("Q0ABC DE Q1ABC UR 579 579 NAME HANS HANS HW? K", 30);
    CHECK_EQ(b.radio.count("tune"), 1);
    const json page = b.display.look("contact");
    CHECK_EQ(page["received"], "579");
    CHECK_EQ(page["name"], "Hans");
    CHECK_EQ(b.look("chat", "says"), "Your report is 579, name Hans, how do you hear me?");
    CHECK_EQ(b.display.send("message", {{"n", 3}}), "");
    CHECK(b.sent("UR 599 599 Q1ABC DE Q0ABC K"));
    CHECK_EQ(b.radio.count("tune"), 1);
    CHECK(b.look("chat", "says").is_null());
    CHECK(b.is("chat", "can_save", nullptr));

    // Saved once, however often it's pressed.
    CHECK_EQ(b.display.change("contact_save"), "");
    b.display.change("contact_save");
    CHECK(b.until(2000, [&] { return b.news() == "In your Logbook: Q1ABC, Hans, 599 sent, 579 received"; }));
    b.rest(200);
    if (!CHECK_EQ(b.others.contacts.size(), 1u)) return;
    const json saved = b.others.contacts[0];
    CHECK_EQ(saved["mode"], "CW");
    CHECK_EQ(saved["tx_pwr"], 5.0);
    CHECK_EQ(saved["open"], true);  // so no site gets it yet
    CHECK(std::abs(saved.value("hz", saved.value("freq", int64_t{0})) - (dial + above)) < 50);
    CHECK_EQ(b.display.look("contact").at("saved"), true);
    CHECK_EQ(b.display.change("contact", {{"name", "Hanna"}}), "");
    CHECK(b.until(1000, [&] { return b.others.contacts[0]["name"] == "Hanna"; }));
    CHECK_EQ(b.others.contacts.size(), 1u);
    CHECK_EQ(b.others.contacts[0]["open"], true);

    // The dial leaves them. Their page stays until somebody else comes, and the sites may have the contact.
    b.radio.knob(dial + 5000);
    CHECK(b.until(1000, [&] { return b.others.contacts[0]["open"] == false; }));
    CHECK_EQ(b.display.look("contact").at("call"), "Q1ABC");
    CHECK(b.look("chat", "can_save").is_string());
    CHECK_EQ(b.display.listen("chat_close"), "");
    CHECK(b.display.look("contact").is_null());
    CHECK(b.until(500, [&] { return b.radio.count("give_back") == 1; }));
    CHECK_EQ(b.radio.last("give_back")["stay"], true);  // where you tuned it
}

// ---- When the dial stays where it is, and when it can't be sure

void lining_up() {
    Chatting b;
    b.hear(calling, -200);
    const auto stays = [&](const json& how, const json& as_before, const std::string& message) {
        b.radio.set(how);
        CHECK_EQ(b.display.send("say", say(message)), "");
        CHECK(b.sent(message));
        b.radio.set(as_before);
        if (!CHECK_EQ(b.radio.count("tune"), 0)) std::fprintf(stderr, "  with %s\n", how.dump().c_str());
    };
    stays({{"rit_hz", 50}}, {{"rit_hz", 0}}, "QSY 1");
    stays({{"xit_hz", -50}}, {{"xit_hz", 0}}, "QSY 2");
    stays({{"split", true}}, {{"split", false}}, "QSY 3");
    stays({{"locked", true}}, {{"locked", false}}, "QSY 4");

    // The chip doesn't say where it is.
    const int sent = b.radio.count("morse");
    b.radio.moves = false;
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    CHECK(b.is("chat", "doing", "sending", 500));
    CHECK_EQ(b.display.send("say", say("TEST")), "");  // waits for it
    CHECK(b.until(2000, [&] { return b.news() == "The radio didn't move. Nothing was sent."; }));
    b.rest(300);
    CHECK_EQ(b.radio.count("morse"), sent);
    CHECK_EQ(b.radio.count("tune"), 1);
    CHECK(b.is("chat", "sending", nullptr));

    // It can't go there. Say why.
    b.radio.knob(dial);
    b.radio.moves = true;
    b.radio.knob(dial + 1);
    b.radio.knob(dial);
    // After a CQ it's whoever comes, and nobody moves for a CQ.
    CHECK_EQ(b.display.send("message", {{"n", 1}}), "");
    CHECK(b.sent("CQ CQ DE Q0ABC K"));
    CHECK_EQ(b.radio.count("tune"), 1);
    b.hear("DE Q1ABC Q1ABC K", -200);
    CHECK_EQ(b.display.look("contact").at("call"), "Q1ABC");
    b.radio.refuses["tune"] = "The big knob is locked.";
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    CHECK(b.until(1000, [&] { return b.news() == "The big knob is locked."; }));
    CHECK_EQ(b.radio.count("morse"), sent + 1);
    b.radio.refuses.clear();

    // A hand on the key while it moves.
    b.radio.moves = false;
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    b.rest(100);
    b.radio.by_hand("E", 20);
    b.radio.moves = true;
    b.radio.knob(dial - 200);
    b.rest(600);
    CHECK_EQ(b.radio.count("morse"), sent + 1);
    CHECK(b.is("chat", "sending", nullptr));
}

// Somebody else answers: the page is theirs, and a press in that moment was for the one before.
void somebody_else() {
    Chatting b;
    b.hear("DE Q1ABC Q1ABC K", 0);
    CHECK_EQ(b.display.change("talk_to", {{"call", "Q5XYZ"}}), "");
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");  // you know whom you chose
    CHECK(b.sent("Q5XYZ DE Q0ABC Q0ABC K"));
    b.hear("Q0ABC DE Q5XYZ UR 559 559 K", 0);
    CHECK_EQ(b.display.send("message", {{"n", 4}}), "");
    CHECK(b.sent("TU 73 Q5XYZ DE Q0ABC E E"));
    CHECK_EQ(b.display.change("contact_save"), "");
    CHECK(b.until(1000, [&] { return b.others.contacts.size() == 1; }));
    b.begins("Q0ABC DE Q1ABC Q1ABC K", 0);
    CHECK(b.until(20'000, [&] { return b.display.look("contact").at("call") == "Q1ABC"; }));
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "The callsign has just changed. Press again.");
    b.rest(1000);
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    CHECK(b.sent("Q1ABC DE Q0ABC Q0ABC K"));
    CHECK_EQ(b.others.contacts.size(), 1u);
    CHECK_EQ(b.others.contacts[0]["call"], "Q5XYZ");
    CHECK_EQ(b.display.look("contact").at("saved"), false);
}

// Too far off for its tone to be meant.
void too_far() {
    Chatting b;
    b.hear("DE Q1ABC Q1ABC K", -300);
    CHECK_EQ(b.lines(), "DE Q1ABC Q1ABC K|");
    CHECK_EQ(b.display.send("message", {{"n", 2}}), "");
    CHECK(b.sent("Q1ABC DE Q0ABC Q0ABC K"));
    CHECK_EQ(b.radio.count("tune"), 0);
}

// ---- By hand

void by_hand() {
    Chatting b;
    b.hear("DE Q1ABC Q1ABC K", 0);
    b.radio.by_hand("Q1ABC DE Q0ABC UR 559 K", 20);
    b.rest(1500);
    CHECK_EQ(b.lines(), "DE Q1ABC Q1ABC K|>Q1ABC DE Q0ABC UR 559 K|");
    CHECK_EQ(b.look("chat", "doing"), "sending");
    CHECK(std::abs(b.look("reading", "wpm").get<int>() - 20) <= 2);
    CHECK(b.is("chat", "doing", "listening", 5000));
    CHECK_EQ(b.display.look("contact").at("sent"), "559");
    CHECK_EQ(b.radio.count("tune"), 0);
    CHECK_EQ(b.radio.count("morse"), 0);
}

// ---- The main screen

void on_the_main_screen() {
    Bench b;
    b.radio.band.station(calling, 30, 0);
    b.rest(3000);
    CHECK_EQ(b.look("reading", "on"), false);
    CHECK_EQ(b.lines(), "");  // nobody asked
    {
        Person other(b.loop, "Mcp");
        CHECK_EQ(other.listen("read", {{"on", true}}), "");
        CHECK(b.is("reading", "on", true));
        b.radio.set({{"mode", "usb"}});
        CHECK(b.is("reading", "on", false));
        b.radio.set({{"mode", "cw-r"}});
        CHECK(b.is("reading", "on", true));
        CHECK_EQ(b.display.listen("read", {{"on", true}}), "");
        CHECK_EQ(b.display.listen("read", {{"on", false}}), "");
        CHECK_EQ(b.look("reading", "on"), true);
    }
    CHECK(b.is("reading", "on", false));  // it went, and nobody else wants it
    CHECK(b.display.listen("read", {{"on", 1}}) != "");

    CHECK_EQ(b.display.listen("read", {{"on", true}}), "");
    CHECK(b.until(20'000, [&] { return b.radio.band.station_done(); }));
    b.rest(6000);
    b.radio.knob(dial + 10'000);
    b.rest(6000);  // noise writes nothing
    CHECK_EQ(b.look("reading", "live"), false);
    CHECK_EQ(b.look("reading", "lines"), json::array());
    CHECK(b.look("reading", "off_hz").is_null() && b.look("reading", "hz").is_null());
    CHECK_EQ(b.look("reading", "quality"), "none");
    b.radio.band.station(calling, 24, 40);
    CHECK(b.is("reading", "live", true, 10'000));
    CHECK(b.until(20'000, [&] { return b.radio.band.station_done(); }));
    const auto last_line = [&] {
        const json lines = b.look("reading", "lines");
        return lines.empty() ? json() : lines.back()["text"];
    };
    CHECK(b.until(4000, [&] { return last_line() == calling; }));
    const json r = b.display.look("reading");
    CHECK(std::abs(r["wpm"].get<int>() - 24) <= 1);
    CHECK(std::abs(r["hz"].get<int>() - 560) <= 10);
    CHECK_EQ(r["quality"], "clear");
    CHECK(b.look("chat", "their_wpm").is_null());  // it's closed
    // What was heard is for the Logbook here too, but there is no contact.
    if (CHECK(b.until(8000, [&] { return b.others.heard.size() >= 1; })))  // it collects them for a while
        CHECK_EQ(b.others.heard.back()["call"], "Q1ABC");
    CHECK(b.display.look("contact").is_null());
    // Where they were is nothing any more.
    b.radio.knob(dial);
    CHECK(b.is("reading", "live", false, 500));
}

// ---- Settings, Radio and the service itself come and go

void comes_back() {
    Chatting b;
    b.hear("Q0ABC DE Q1ABC UR 569 K", 0);
    CHECK_EQ(b.display.send("message", {{"n", 3}}), "");
    CHECK(b.sent("UR 599 599 Q1ABC DE Q0ABC K"));
    b.rest(300);
    b.stop();
    b.start();
    CHECK_EQ(b.look("chat", "open"), false);
    CHECK_EQ(b.display.listen("chat_open"), "");
    const json page = b.display.look("contact");
    CHECK_EQ(page["call"], "Q1ABC");
    CHECK_EQ(page["received"], "569");
    CHECK_EQ(page["saved"], false);
    CHECK_EQ(b.display.change("contact_save"), "");
    CHECK(b.until(1000, [&] { return b.others.contacts.size() == 1; }));

    // Radio is away for a moment: nothing can be sent, and then Chat borrows it again.
    b.radio.calls.clear();
    b.radio.away();
    CHECK(b.is("chat", "can_send", "The radio isn't ready yet."));
    b.radio.back();
    CHECK(b.until(1000, [&] { return b.radio.count("borrow") == 1; }));
    CHECK(b.is("chat", "can_send", nullptr));
    // Somebody else takes the radio: Chat closes.
    b.radio.set({{"borrowed", {{"by", "scanner"}, {"why", "Scanner"}}}});
    CHECK(b.is("chat", "open", false));
    CHECK_EQ(b.news(), "Somebody took the radio back.");
}
}  // namespace

int main(int argc, char** argv) {
    lay_out_the_data(NARROW, WORDS);
    const std::vector<std::pair<std::string, std::function<void()>>> all{
        {"who_may_what", who_may_what},
        {"what_ends_it", what_ends_it},
        {"above", [] { a_contact("cw", 200); }},
        {"below", [] { a_contact("cw-r", -200); }},
        {"lining_up", lining_up},
        {"too_far", too_far},
        {"somebody_else", somebody_else},
        {"by_hand", by_hand},
        {"main_screen", on_the_main_screen},
        {"comes_back", comes_back}};
    // Without a name: those two that need no station.
    const std::vector<std::string> wanted = argc > 1
                                                ? std::vector<std::string>(argv + 1, argv + argc)
                                                : std::vector<std::string>{"who_may_what", "what_ends_it"};
    for (const auto& [name, test] : all)
        if (std::find(wanted.begin(), wanted.end(), name) != wanted.end()) test();
    return checks_failed();
}
