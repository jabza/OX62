// Whom a Morse message goes to, step by step.
#include "their_call.hpp"

#include "check.hpp"

using namespace ox;

namespace {
struct Contact {
    TheirCall their;
    TheirCall::Now now{.hz = 14'030'000, .mine = "N0CALL"};
    int64_t time = 1'798'676'000;

    std::string words() { return their.follow(now).words(); }
    std::string reads(const char* call, bool certain = true, const char* how = "de") {
        now.from = {{"call", call}, {"certain", certain}, {"how", how}, {"time", time += 10}};
        return words();
    }
    std::string tunes(double by) {
        now.hz += by;
        return words();
    }
    void sends(const char* text) {
        const std::string all = text;
        their.sent(all, all.find("{TO}") == all.npos ? "" : their.follow(now).call, now.hz);
    }
};

void it_is_read() {
    Contact c;
    CHECK_EQ(c.words(), "");
    CHECK_EQ(c.reads("DL0CALL", false, "cq"), "DL0CALL?");
    CHECK_EQ(c.reads("DL0CALL", true, "cq"), "DL0CALL");
    CHECK_EQ(c.reads("DL0CALL", false), "DL0CALL");  // and stays certain
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");         // nobody has answered anybody yet: the last one
    c.now.from = nullptr;                            // the box has gone
    CHECK_EQ(c.words(), "OK0CALL");
    CHECK_EQ(c.tunes(250), "OK0CALL");  // lining up
    CHECK_EQ(c.tunes(400), "");

    Contact d;  // twice, with a silence or a turn of the dial between
    CHECK_EQ(d.reads("DL0CALL", false, "cq"), "DL0CALL?");
    CHECK_EQ(d.words(), "DL0CALL?");
    d.now.from = nullptr;
    CHECK_EQ(d.tunes(50), "DL0CALL?");
    CHECK_EQ(d.reads("DL0CALL", false, "cq"), "DL0CALL");
}

void you_are_not_them() {
    Contact c;
    for (const char* me : {"N0CALL", "N0CALL/P", "F/N0CALL"}) CHECK_EQ(c.reads(me), "");
    c.now.mine = "N0CALL/P";
    CHECK_EQ(c.reads("N0CALL"), "");
    c.now.mine = "";
    CHECK_EQ(c.reads("DL0CALL"), "DL0CALL");
}

void a_contact_lasts() {
    Contact c;
    c.reads("DL0CALL", true, "cq");
    c.sends("{TO} DE {MY} {MY} K");
    CHECK_EQ(c.reads("OK0CALL"), "DL0CALL");
    CHECK_EQ(c.reads("OK0CALL", false, "cq"), "DL0CALL");
    CHECK_EQ(c.reads("DL0CALL"), "DL0CALL");
    c.sends("TU 73 {TO} DE {MY} E E");
    CHECK_EQ(c.words(), "DL0CALL");  // for a second goodbye
    CHECK_EQ(c.reads("DL0CALL"), "DL0CALL");
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");

    // A goodbye in your own words.
    c.sends("{TO} DE {MY} {MY} K");
    c.sends("TU 73");
    CHECK_EQ(c.words(), "OK0CALL");
    CHECK_EQ(c.reads("DL0CALL"), "DL0CALL");
    c.sends("{TO} DE {MY} {MY} K");
    c.sends("GL ES 73 DE {MY} SK");
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");

    // Who broke in, or was read badly, during the contact doesn't come up with your goodbye.
    Contact d;
    d.reads("DL0CALL", true, "cq");
    d.sends("{TO} DE {MY} {MY} K");
    d.reads("OK0CALL");
    d.sends("TU 73 {TO} DE {MY} E E");
    CHECK_EQ(d.words(), "DL0CALL");
    d.sends("TU 73");
    CHECK_EQ(d.words(), "DL0CALL");
    CHECK_EQ(d.reads("OK0CALL"), "OK0CALL");

    // They didn't hear you, and somebody else calls anyone.
    c.sends("{TO} DE {MY} {MY} K");
    CHECK_EQ(c.reads("PA0CALL", true, "cq"), "PA0CALL");

    // Lining up on them is fine. Further on somebody else sends.
    c.sends("{TO} DE {MY} {MY} K");
    CHECK_EQ(c.tunes(250), "PA0CALL");
    CHECK_EQ(c.tunes(100), "");
}

void you_call_anyone() {
    Contact c;
    CHECK_EQ(c.reads("PA0CALL", true, "alone"), "");  // answers somebody else
    c.reads("DL0CALL", true, "cq");
    c.sends("CQ CQ DE {MY} {MY} K");
    CHECK_EQ(c.words(), "");  // what was read before doesn't count again
    CHECK_EQ(c.words(), "");
    CHECK_EQ(c.reads("OK0CALL", true, "alone"), "OK0CALL");
    c.sends("UR {RST} {RST} {TO} DE {MY} K");
    CHECK_EQ(c.reads("PA0CALL", true, "alone"), "OK0CALL");
    c.sends("CQ CQ DE {MY} {MY} K");
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");  // the same one again, with new words
    c.sends("CQ CQ DE {MY} {MY} K");
    c.tunes(5000);
    CHECK_EQ(c.reads("PA0CALL", true, "alone"), "");

    Contact contest;
    contest.reads("DL0CALL", true, "cq");
    contest.sends("{TO} 5NN 001");
    contest.sends("TEST DE {MY} {MY}");
    CHECK_EQ(contest.words(), "");
    CHECK_EQ(contest.reads("OK0CALL", true, "alone"), "OK0CALL");

    Contact other;  // somebody calls DL0CALL, who isn't here
    other.now.live = true;
    other.sends("CQ CQ DE {MY} {MY} K");
    CHECK_EQ(other.reads("DL0CALL", false, "alone"), "DL0CALL?");
    other.now.from = nullptr;  // "DL0CALL 5NN"
    CHECK_EQ(other.words(), "");
    CHECK_EQ(other.reads("OK0CALL", false, "alone"), "OK0CALL?");
    other.now.from["certain"] = true;  // that was all they sent
    CHECK_EQ(other.words(), "OK0CALL");
    other.now.from = nullptr;
    CHECK_EQ(other.words(), "OK0CALL");
    other.sends("CQ CQ DE {MY} {MY} K");
    other.reads("PA0CALL", false, "alone");
    other.now.from = nullptr;
    other.now.live = false;  // a silence
    CHECK_EQ(other.words(), "PA0CALL?");

    Contact d;  // your own words without a callsign change nothing
    d.reads("DL0CALL");
    d.sends("QRL?");
    CHECK_EQ(d.words(), "DL0CALL");
}

void you_type_it() {
    Contact c;
    c.reads("DL0CAWL", false);
    c.their.typed("DL0CALL", c.now.hz);
    CHECK_EQ(c.words(), "DL0CALL");
    CHECK_EQ(c.reads("DL0CAWL", true, "cq"), "DL0CALL");  // read badly twice
    c.sends("{TO} DE {MY} {MY} K");
    CHECK_EQ(c.reads("DL0CAWL", true, "cq"), "DL0CALL");
    CHECK_EQ(c.tunes(900), "DL0CALL");
    c.their.typed("", c.now.hz);
    CHECK_EQ(c.words(), "");
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");
    c.their.typed("DL0CALL", c.now.hz);
    c.sends("TU 73 {TO} DE {MY} E E");
    CHECK_EQ(c.reads("OK0CALL"), "OK0CALL");
    c.their.typed("DL0CALL", c.now.hz);
    CHECK_EQ(c.tunes(1001), "");
}

void it_comes_from_activity() {
    Contact c;
    c.now.activity = "DL0CALL/P";
    CHECK_EQ(c.words(), "DL0CALL/P");
    CHECK_EQ(c.reads("OK0CALL", false), "DL0CALL/P");
    CHECK_EQ(c.reads("OK0CALL"), "DL0CALL/P");  // calls them
    CHECK_EQ(c.reads("OK0CALL", true, "cq"), "OK0CALL");
    Contact d;
    d.now.activity = "DL0CALL/P";
    d.words();
    d.now.activity = "";  // tuned away, or the list says so
    CHECK_EQ(d.words(), "");

    Contact me;  // you're the one on the hill
    me.now.activity = "N0CALL/P";
    CHECK_EQ(me.words(), "");
    CHECK_EQ(me.reads("OK0CALL", false), "OK0CALL?");

    Contact caller;  // the report is old, and you call anyone
    caller.now.activity = "DL0CALL/P";
    caller.words();
    caller.sends("CQ CQ DE {MY} {MY} K");
    CHECK_EQ(caller.words(), "");
    CHECK_EQ(caller.reads("OK0CALL", false), "OK0CALL?");
    caller.now.activity = "PA0CALL/P";
    CHECK_EQ(caller.tunes(5000), "PA0CALL/P");
    caller.their.typed("", caller.now.hz);
    CHECK_EQ(caller.words(), "");

    Contact away;  // read there too, and 500 Hz further on the list says nobody
    away.now.activity = "DL0CALL/P";
    away.reads("DL0CALL/P");
    away.now.activity = "";
    CHECK_EQ(away.tunes(500), "");
}

void nonsense() {
    Contact c;
    for (const json& from :
         {json(5), json("DL0CALL"), json::array({1}), json{{"call", 5}},
          json{{"call", ""}, {"certain", true}}, json{{"call", std::string(400, 'A')}, {"certain", true}},
          json{{"how", nullptr}}}) {
        c.now.from = from;
        CHECK_EQ(c.words(), "");
    }
    c.now.hz = std::nan("");
    c.words();
    c.now.hz = 14'030'000;
    CHECK_EQ(c.reads("DL0CALL"), "DL0CALL");
}
}  // namespace

int main() {
    it_is_read();
    you_are_not_them();
    a_contact_lasts();
    you_call_anyone();
    you_type_it();
    it_comes_from_activity();
    nonsense();
    return checks_failed();
}
