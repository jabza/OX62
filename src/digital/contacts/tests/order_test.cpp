// What the design promises of a contact, Call CQ and Auto, one after the other.
#include "check.hpp"
#include "played.hpp"

using namespace ox::digital::contacts;
using Texts = std::vector<std::string>;

namespace {
// Turns go by in pairs: our message in one, theirs in the next. Leaves us where theirs was read.
void round(Played& p, const std::string& they, int db = -10) {
    p.turns(2);
    if (!they.empty()) p.hear(they, db);
}

void test_answering() {
    Played p;
    CHECK_EQ(p.answer("CQ Q9XYZ JO31", "Q9XYZ", -7), "");
    round(p, "Q0ABC Q9XYZ -12", -7);
    CHECK_EQ(p.order.contact()->received_db.value_or(0), -12);
    CHECK_EQ(p.order.contact()->sent_db.has_value(), false);
    CHECK(p.saved.empty());
    round(p, "Q0ABC Q9XYZ RR73", -9);  // weaker now, but they keep the report they had
    CHECK_EQ(p.saved.size(), 1u);
    p.turns(8);
    CHECK_EQ(p.texts(), joined({"Q9XYZ Q0ABC IO91", "Q9XYZ Q0ABC R-07", "Q9XYZ Q0ABC 73"}));
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.saved[0].grid, "JO31");
    CHECK_EQ(p.saved[0].sent_db, -7);
    CHECK_EQ(p.saved[0].received_db, -12);
    CHECK_EQ(p.saved[0].began, p.air[0].time);
    CHECK(!p.order.armed());
    CHECK(p.words.empty());
}

// Each kind of message they may have sent us last, and what goes out on a press.
void test_first_message() {
    const std::map<std::string, std::string> asked{
        {"CQ Q9XYZ JO31", "Q9XYZ Q0ABC IO91"},      {"CQ DX Q9XYZ JO31", "Q9XYZ Q0ABC IO91"},
        {"Q1AAA Q9XYZ -03", "Q9XYZ Q0ABC IO91"},    {"Q0ABC Q9XYZ JO31", "Q9XYZ Q0ABC -10"},
        {"Q0ABC Q9XYZ", "Q9XYZ Q0ABC -10"},         {"Q0ABC Q9XYZ -12", "Q9XYZ Q0ABC R-10"},
        {"Q0ABC Q9XYZ R-12", "Q9XYZ Q0ABC R-10"},   {"Q0ABC Q9XYZ RR73", "Q9XYZ Q0ABC IO91"},
        {"Q0ABC Q9XYZ 559 0013", "Q9XYZ Q0ABC -10"}};
    for (const auto& [they, we] : asked) {
        Played p;
        CHECK_EQ(p.answer(they, "Q9XYZ"), "");
        p.turns(1);
        CHECK_EQ(p.texts(), joined({we}));
        CHECK(p.saved.empty());
    }
    Played p;
    CHECK_EQ(p.answer("Q0ABC Q9XYZ 73", "Q9XYZ"), "Q9XYZ said 73, so that contact is over.");
    p.turns(2);
    CHECK(p.air.empty());
}

void test_when() {
    // Up to 1.5 s into the right turn it still goes out in it.
    Played early;
    early.until(early.turn() + 1.2);
    early.answer("CQ Q9XYZ JO31", "Q9XYZ");
    early.turns(1);
    CHECK_EQ(early.air.size(), 1u);
    // Later it waits for our next turn, and not for theirs.
    Played late;
    const double first = late.turn();
    late.until(first + 1.6);
    late.answer("CQ Q9XYZ JO31", "Q9XYZ");
    late.turns(2);
    CHECK(late.air.empty());
    late.turns(1);
    CHECK_EQ(late.air.size(), 1u);
    CHECK_EQ(late.air[0].turn, first + 30);
}

void test_tries() {
    Played p;
    p.answer("CQ Q9XYZ JO31", "Q9XYZ");
    p.turns(12);
    CHECK_EQ(p.texts(), joined(Texts(6, "Q9XYZ Q0ABC IO91")));
    CHECK(p.words.empty());  // the last one may still be answered
    p.turns(2);
    CHECK_EQ(joined(p.words), joined({"No answer from Q9XYZ. Not saved."}));
    CHECK(!p.order.armed());
    p.turns(20);
    CHECK_EQ(p.air.size(), 6u);
    CHECK(p.saved.empty());
}

void test_late_confirmation() {
    Played p;
    p.answer("CQ Q9XYZ JO31", "Q9XYZ", -7);
    round(p, "Q0ABC Q9XYZ -12");
    p.turns(20);
    CHECK_EQ(joined(p.words), joined({"No answer from Q9XYZ. Not saved."}));
    const size_t sent = p.air.size();
    p.hear("Q0ABC Q9XYZ RR73");  // minutes later
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.saved[0].sent_db, -10);
    p.hear("Q0ABC Q9XYZ RR73");
    p.turns(10);
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.air.size(), sent);  // nobody pressed for that
}

// They didn't get our last message and ask again.
void test_repeats() {
    Played p;
    p.answer("Q0ABC Q9XYZ JO31", "Q9XYZ", -7);
    round(p, "Q0ABC Q9XYZ R-12");
    CHECK_EQ(p.saved.size(), 1u);
    round(p, "Q0ABC Q9XYZ R-12");
    round(p, "");
    round(p, "Q0ABC Q9XYZ R-12");
    round(p, "Q0ABC Q9XYZ 73");
    CHECK(!p.order.armed());
    round(p, "Q0ABC Q9XYZ R-12");  // after their 73 nothing is asked for any more
    p.turns(10);
    CHECK_EQ(p.texts(),
             joined({"Q9XYZ Q0ABC -07", "Q9XYZ Q0ABC RR73", "Q9XYZ Q0ABC RR73", "Q9XYZ Q0ABC RR73"}));
    CHECK_EQ(p.saved.size(), 1u);

    // Somebody who never stops asking gets it six times.
    Played q;
    q.answer("Q0ABC Q9XYZ JO31", "Q9XYZ", -7);
    for (int i = 0; i < 20; ++i) round(q, "Q0ABC Q9XYZ R-12");
    CHECK_EQ(q.air.size(), 7u);
    CHECK_EQ(q.saved.size(), 1u);
}

// Their message is read when ours has begun: it still changes what goes out, up to a point.
void test_read_late() {
    Played p;
    p.answer("Q0ABC Q9XYZ JO31", "Q9XYZ", -7);
    p.turns(2);
    p.until(p.turn() + 0.7);
    CHECK_EQ(p.air.back().text, "Q9XYZ Q0ABC -07");
    p.hear("Q0ABC Q9XYZ R-12");
    p.until(p.turn() + 14);
    CHECK_EQ(p.texts(), joined({"Q9XYZ Q0ABC -07", "Q9XYZ Q0ABC -07", "Q9XYZ Q0ABC RR73"}));
    CHECK_EQ(p.air[1].turn, p.air[2].turn);

    Played q;
    q.answer("Q0ABC Q9XYZ JO31", "Q9XYZ", -7);
    q.turns(2);
    q.until(q.turn() + 2);
    q.hear("Q0ABC Q9XYZ R-12");
    CHECK_EQ(q.saved.size(), 1u);
    q.until(q.turn() + 14);
    CHECK(q.air.back().whole);  // not cut for one that comes too late
    CHECK_EQ(q.air.back().text, "Q9XYZ Q0ABC -07");
    q.turns(3);
    CHECK_EQ(q.air.back().text, "Q9XYZ Q0ABC RR73");
}

void test_another_row() {
    Played p;
    p.answer("CQ Q9XYZ JO31", "Q9XYZ");
    p.until(p.turn() + 5);
    p.answer("CQ Q9XYZ JO31", "Q9XYZ");  // whom we're working already
    CHECK(p.on_air);
    p.answer("CQ Q1AAA JO31", "Q1AAA");
    CHECK(!p.on_air);  // at once
    p.until(p.turn() + 44);
    CHECK_EQ(p.texts(), joined({"Q9XYZ Q0ABC IO91", "Q1AAA Q0ABC IO91"}));
    CHECK(!p.air[0].whole);
    p.stop();
    p.turns(20);
    CHECK_EQ(p.air.size(), 2u);
    CHECK(!p.order.armed());
}

void test_call_cq() {
    Played p;
    p.until(p.turn() + 5);
    p.call_cq();
    p.turns(26);
    CHECK_EQ(p.air.size(), 12u);  // six minutes
    for (const Sent& s : p.air) CHECK_EQ(s.text, "CQ Q0ABC IO91");
    CHECK_EQ(p.air[1].turn - p.air[0].turn, 30.0);
    p.turns(1);
    CHECK_EQ(joined(p.words), joined({"Nobody answered in 6 minutes. Press Call CQ to go on."}));
    CHECK(!p.order.armed());

    // Three at once: the one from a new country, though it's the weakest. Then it stops.
    Played q;
    q.known["Q9XYZ"] = somebody_in("OC", true);
    q.call_cq();
    q.turns(2);
    for (const auto& [text, db] : std::map<std::string, int>{
             {"Q0ABC Q1AAA JO31", 5}, {"Q0ABC Q9XYZ QF22", -18}, {"Q0ABC Q2BBB JO31", -3}})
        q.hear(text, db);
    round(q, "Q0ABC Q9XYZ R-02");
    q.turns(30);
    CHECK_EQ(q.texts(), joined({"CQ Q0ABC IO91", "Q9XYZ Q0ABC -18", "Q9XYZ Q0ABC RR73"}));
    CHECK(!q.order.armed());

    // Two new countries: the stronger. None: the strongest.
    for (const bool fresh : {true, false}) {
        Played r;
        r.known["Q9XYZ"] = r.known["Q2BBB"] = somebody_in("OC", fresh);
        r.call_cq();
        r.turns(2);
        r.hear("Q0ABC Q9XYZ QF22", -18);
        r.hear("Q0ABC Q2BBB QF22", -11);
        r.hear("Q0ABC Q1AAA JO31", 5);
        r.turns(1);
        CHECK_EQ(r.air.back().text, fresh ? "Q2BBB Q0ABC -11" : "Q1AAA Q0ABC +05");
    }
}

// Ten callers and as many calls for CQ, and nobody pressed anything.
void test_silent() {
    Played p;
    for (int i = 0; i < 10; ++i) {
        p.hear("Q0ABC Q" + std::to_string(i) + "XYZ JO31", i);
        p.hear("CQ Q" + std::to_string(i) + "AAA JO31", i);
        p.turns(1);
    }
    CHECK(p.air.empty());
    CHECK(!p.order.armed());
}

void test_auto_callers() {
    Played p;
    p.set_auto(true);
    CHECK_EQ(p.order.is_auto(), true);
    p.hear("CQ Q3CCC JO31", 9);
    p.hear("Q0ABC Q1AAA JO31", -15);
    p.hear("Q0ABC Q9XYZ JO31", -7);
    round(p, "Q0ABC Q9XYZ R-12", -7);  // callers go before a CQ, and the stronger one first
    CHECK_EQ(p.saved.size(), 1u);
    p.hear("Q0ABC Q1AAA JO31", -15);
    round(p, "Q0ABC Q1AAA JO31", -15);
    p.turns(1);
    CHECK_EQ(p.texts(), joined({"Q9XYZ Q0ABC -07", "Q9XYZ Q0ABC RR73", "Q1AAA Q0ABC -15"}));
    CHECK_EQ(p.saved.size(), 1u);
    // One that was contacted today is left for the person.
    p.stop();
    p.set_auto(true);
    p.hear("Q0ABC Q9XYZ JO31");
    p.turns(4);
    CHECK_EQ(p.air.size(), 3u);
}

void test_auto_cqs() {
    const auto answered = [](const std::string& text, const Known& k) {
        Played p;
        p.known["Q9XYZ"] = k;
        p.set_auto(true);
        p.hear(text);
        p.turns(1);
        return !p.air.empty();
    };
    Known contacted = somebody_in("EU");
    contacted.contacted = true;
    CHECK(answered("CQ Q9XYZ JO31", somebody_in("EU")));
    CHECK(!answered("CQ Q9XYZ JO31", contacted));
    CHECK(answered("CQ DX Q9XYZ QF22", somebody_in("OC")));
    CHECK(!answered("CQ DX Q9XYZ JO31", somebody_in("EU")));
    CHECK(!answered("CQ DX Q9XYZ JO31", somebody_in("")));
    CHECK(answered("CQ EU Q9XYZ QF22", somebody_in("OC")));
    CHECK(!answered("CQ NA Q9XYZ QF22", somebody_in("OC")));
    CHECK(answered("CQ POTA Q9XYZ JO31", somebody_in("EU")));
    CHECK(answered("CQ SOTA Q9XYZ", somebody_in("EU")));
    for (const char* contest : {"TEST", "FD", "RU", "WW"})
        CHECK(!answered(std::string("CQ ") + contest + " Q9XYZ JO31", somebody_in("OC")));
    CHECK(!answered("CQ 123 Q9XYZ JO31", somebody_in("EU")));
    CHECK(!answered("CQ Q0ABC IO91", somebody_in("EU")));  // ourselves

    // New countries first, then the strongest.
    Played p;
    p.known["Q9XYZ"] = somebody_in("OC", true);
    p.set_auto(true);
    p.hear("CQ Q1AAA JO31", 5);
    p.hear("CQ Q9XYZ QF22", -20);
    p.turns(1);
    CHECK_EQ(p.texts(), joined({"Q9XYZ Q0ABC IO91"}));

    // Nothing is known of them yet, so nobody can say whether they are new.
    Played q;
    Order unknowing(q.rules, [](const std::string&) { return std::optional<Known>(); }, q.tried);
    unknowing.set_auto(true, q.now);
    unknowing.heard({q.turn() - 15, 3, said("CQ Q9XYZ JO31")}, q.now);
    CHECK(!unknowing.plan(q.now));
}

// Auto calls nobody of whom it isn't sure, and nobody twice a day, also when they call us.
void test_auto_leaves_alone() {
    const auto answered = [](const std::optional<Known>& k) {
        Played p;
        Order order(p.rules, [&](const std::string&) { return k; }, p.tried);
        order.set_auto(true, p.now);
        order.heard({p.turn() - 15, 3, said("Q0ABC Q9XYZ JO31")}, p.now);
        return order.plan(p.now).has_value();
    };
    Known before = somebody_in("EU");
    before.contacted = true;
    CHECK(answered(before));
    CHECK(!answered(std::nullopt));
    before.contacted_today = true;
    CHECK(!answered(before));

    // The Logbook may not have said so yet of a contact from just now.
    for (const bool next_day : {false, true}) {
        Played p;
        p.set_auto(true);
        p.hear("Q0ABC Q9XYZ JO31");
        round(p, "Q0ABC Q9XYZ R-12");
        p.turns(8);
        CHECK_EQ(p.saved.size(), 1u);
        CHECK_EQ(p.air.size(), 2u);
        p.known.clear();
        p.now += next_day ? 24 * 60 * 60 : 0;
        p.set_auto(true);
        p.hear("Q0ABC Q9XYZ JO31");
        p.turns(1);
        CHECK_EQ(p.air.size(), next_day ? 3u : 2u);
    }
}

// Weak ones take longer to read than there is time: they are answered a turn later, if they haven't gone on.
void test_auto_read_late() {
    for (const bool goes_on : {false, true}) {
        Played p;
        p.set_auto(true);
        p.turns(1);
        p.until(p.turn() + 3);
        p.hear("Q0ABC Q9XYZ JO31", -20);
        const double turn = p.turn();
        p.until(turn + 14.5);
        CHECK(p.air.empty());
        p.until(turn + 29.5);
        if (goes_on) p.hear("Q1AAA Q9XYZ JO31", -20, turn + 15);
        p.until(turn + 40);
        CHECK_EQ(p.air.size(), goes_on ? 0u : 1u);
        if (!goes_on) CHECK_EQ(p.air[0].turn, turn + 30);
    }
}

void test_auto_gives_way() {
    Played p;
    p.set_auto(true);
    p.hear("CQ Q9XYZ JO31");
    p.turns(2);
    CHECK_EQ(p.air.size(), 1u);
    p.hear("Q1AAA Q9XYZ -03");  // they took somebody else
    p.turns(6);
    CHECK_EQ(p.air.size(), 1u);
    p.hear("CQ Q9XYZ JO31");  // and are free again
    p.until(p.turn() + 0.7);
    CHECK_EQ(p.air.size(), 2u);
    p.hear("Q1AAA Q9XYZ RR73", -10, p.turn() - 15);
    CHECK(p.on_air);  // that was in the same turn as their CQ, so it says nothing of now
    p.turns(2);
    p.until(p.turn() + 3);
    CHECK_EQ(p.air.size(), 3u);
    p.hear("Q1AAA Q9XYZ -03");
    CHECK(!p.on_air);  // also in the middle of ours
    CHECK(p.order.is_auto());
    CHECK(p.saved.empty());

    // A person who chose them goes on.
    Played q;
    q.answer("CQ Q9XYZ JO31", "Q9XYZ");
    q.turns(2);
    q.hear("Q1AAA Q9XYZ -03");
    q.turns(1);
    CHECK_EQ(q.air.size(), 2u);
}

void test_auto_tried() {
    Played p;
    p.set_auto(true);
    p.hear("CQ Q9XYZ JO31");
    p.turns(16);
    CHECK_EQ(p.air.size(), 6u);
    p.order.touched(p.now);
    p.hear("CQ Q9XYZ JO31");
    p.hear("Q0ABC Q9XYZ JO31");
    p.turns(4);
    CHECK_EQ(p.air.size(), 6u);
    p.until(p.now + 30 * 60);
    p.set_auto(true);
    p.hear("CQ Q9XYZ JO31");
    p.turns(1);
    CHECK_EQ(p.air.size(), 7u);
}

void test_auto_with_cq() {
    Played p;
    p.set_auto(true);
    p.call_cq();
    p.turns(2);
    p.hear("CQ Q1AAA JO31", 10);  // other people's aren't answered now
    p.turns(2);
    CHECK_EQ(p.texts(), joined(Texts(2, "CQ Q0ABC IO91")));
    p.hear("Q0ABC Q9XYZ JO31", -7);
    p.turns(2);
    p.hear("Q0ABC Q9XYZ R-12", -7);
    p.turns(6);
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.air.back().text, "CQ Q0ABC IO91");  // it goes on
    CHECK(p.words.empty());
    p.turns(26);
    CHECK_EQ(joined(p.words), joined({"Nobody answered in 6 minutes. Press Call CQ to go on."}));
    CHECK(p.order.is_auto());
    const size_t sent = p.air.size();
    p.hear("CQ Q1AAA JO31", 10);
    p.turns(1);
    CHECK_EQ(p.air.size(), sent + 1);
}

// Call CQ went on after a contact because of Auto, so it ends with it. Before one, it's the person's own.
void test_auto_off_while_calling() {
    for (const bool worked : {false, true}) {
        Played p;
        p.set_auto(true);
        p.call_cq();
        p.turns(2);
        if (worked) {
            p.hear("Q0ABC Q9XYZ JO31");
            p.turns(2);
            p.hear("Q0ABC Q9XYZ R-12");
            p.turns(4);
            CHECK_EQ(p.saved.size(), 1u);
        }
        CHECK_EQ(p.air.back().text, "CQ Q0ABC IO91");
        p.turns(1);
        p.set_auto(false);
        CHECK_EQ(p.order.armed(), !worked);
        const size_t sent = p.air.size();
        p.turns(4);
        CHECK_EQ(p.air.size(), sent + (worked ? 0 : 2));
    }
    // One that Auto had chosen and not called yet isn't called any more.
    Played p;
    p.set_auto(true);
    p.hear("CQ Q9XYZ JO31");
    CHECK(p.order.armed());
    p.set_auto(false);
    CHECK(!p.order.armed());
    p.turns(3);
    CHECK(p.air.empty());
}

void test_auto_off() {
    // Pressing it again lets the contact finish.
    Played p;
    p.set_auto(true);
    p.hear("Q0ABC Q9XYZ JO31", -7);
    p.turns(2);
    p.set_auto(false);
    p.hear("Q0ABC Q9XYZ R-12", -7);
    p.turns(2);
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.air.back().text, "Q9XYZ Q0ABC RR73");
    p.hear("Q0ABC Q1AAA JO31");
    p.turns(12);
    CHECK_EQ(p.air.size(), 2u);
    CHECK(!p.order.armed());

    // Somebody was only chosen, and nothing has gone out: that's nothing to finish.
    Played q;
    q.until(q.turn() + 14);
    q.set_auto(true);
    q.hear("CQ Q9XYZ JO31", -7, q.turn());
    CHECK(q.given.has_value());
    q.set_auto(false);
    q.turns(3);
    CHECK(q.air.empty());

    // Stop ends all of it, and the same caller's next call isn't answered.
    Played r;
    r.set_auto(true);
    r.hear("Q0ABC Q9XYZ JO31", -7);
    r.until(r.turn() + 5);
    r.stop();
    CHECK(!r.on_air);
    CHECK(!r.order.is_auto());
    r.turns(1);
    r.hear("Q0ABC Q9XYZ JO31", -7);
    r.turns(6);
    CHECK_EQ(r.air.size(), 1u);

    // Pressing a row goes first, and Auto carries on after it.
    Played s;
    s.set_auto(true);
    s.answer("CQ Q9XYZ JO31", "Q9XYZ", -7);
    s.turns(2);
    s.hear("Q0ABC Q9XYZ -12");
    s.turns(2);
    s.hear("Q0ABC Q9XYZ RR73");
    s.turns(2);
    s.hear("CQ Q1AAA JO31");
    s.turns(1);
    CHECK_EQ(s.air.back().text, "Q1AAA Q0ABC IO91");
}

void test_untouched() {
    const std::string off = "Auto is off, because nobody has touched the radio for 30 minutes.";
    Played p;
    p.set_auto(true);
    p.until(p.now + 29 * 60);
    p.order.touched(p.now);
    p.until(p.now + 29 * 60);
    CHECK(p.order.is_auto());
    p.hear("Q0ABC Q9XYZ JO31", -7);
    p.turns(4);
    CHECK(p.order.is_auto());  // over the time, with a contact under way
    p.turns(2);
    p.hear("Q0ABC Q9XYZ R-12", -7);
    p.turns(3);
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.air.back().text, "Q9XYZ Q0ABC RR73");
    CHECK(!p.order.is_auto());
    CHECK_EQ(joined(p.words), joined({off}));
    p.hear("Q0ABC Q1AAA JO31");
    p.turns(4);
    CHECK_EQ(p.air.back().text, "Q9XYZ Q0ABC RR73");
}

// The last word of a contact can be read when the next turn has begun. Nobody else is called in that turn
// either.
void test_untouched_just_after_a_turn() {
    for (const int minutes : {28, 30}) {
        Played p;
        p.set_auto(true);
        p.until(p.turn() + minutes * 60 - 15);
        p.hear("CQ Q9XYZ JO31", -7);
        p.turns(2);
        CHECK_EQ(p.air.size(), 1u);
        p.until(p.turn() + 0.7);
        p.hear("Q0ABC Q1AAA JO31", -3);
        p.hear("Q2BBB Q9XYZ -11");  // they chose somebody else
        p.turns(4);
        CHECK_EQ(p.air.back().text, minutes == 30 ? "Q9XYZ Q0ABC IO91" : "Q1AAA Q0ABC -03");
        CHECK_EQ(p.order.is_auto(), minutes != 30);
    }
}

void test_clock_set_back() {
    Played p;
    p.answer("CQ Q9XYZ JO31", "Q9XYZ");
    p.turns(3);
    const size_t sent = p.air.size();
    CHECK(sent >= 1);
    p.cut();
    p.now -= 3 * 60 * 60;
    p.order.sent(false, p.now);
    p.order.turn(p.now);
    p.act();
    p.turns(4);
    CHECK(p.air.size() > sent);
    p.turns(40);
    CHECK(!p.order.armed());
}

// The clock is put back by some seconds, so the turn that we have sent in begins once more.
void test_never_twice_in_a_turn() {
    Played p;
    p.answer("CQ Q9XYZ JO31", "Q9XYZ");
    const double turn = p.turn();
    p.until(turn + 14);
    CHECK_EQ(p.air.size(), 1u);
    CHECK(!p.on_air);
    p.now = turn + 1;
    p.act();
    p.until(turn + 14);
    CHECK_EQ(p.air.size(), 1u);
}

// The clock was hours ahead, and is put right while nothing has been sent yet.
void test_limits_when_the_clock_is_set_back() {
    for (const bool cq : {false, true}) {
        Played p;
        cq ? p.call_cq() : p.set_auto(true);
        p.cut();
        p.now -= 3 * 60 * 60;
        p.order.turn(p.now);
        p.act();
        p.until(p.now + (cq ? 7 : 31) * 60);
        CHECK(!p.order.armed());
    }
}

void test_long_callsigns() {
    Rules r = Played::usual();
    r.me.call = "PA/Q0ABC";
    Played p(r);
    p.call_cq();
    p.turns(2);
    p.hear("<PA/Q0ABC> Q9XYZ", -7);
    p.turns(2);
    p.hear("<PA/Q0ABC> Q9XYZ R-12", -7);
    p.turns(2);
    CHECK_EQ(p.texts(), joined({"CQ PA/Q0ABC", "Q9XYZ <PA/Q0ABC> -07", "<Q9XYZ> PA/Q0ABC RR73"}));
    CHECK_EQ(p.saved.size(), 1u);
    CHECK_EQ(p.answer("CQ PJ4/Q1AAA", "PJ4/Q1AAA"),
             "A message has no room for both your callsign and PJ4/Q1AAA.");

    Played q;
    q.answer("CQ PJ4/Q9XYZ", "PJ4/Q9XYZ", 3);
    q.turns(2);
    q.hear("Q0ABC <PJ4/Q9XYZ> +05", 3);
    q.turns(2);
    q.hear("<Q0ABC> PJ4/Q9XYZ RR73", 3);
    q.turns(1);
    CHECK_EQ(q.texts(), joined({"<PJ4/Q9XYZ> Q0ABC IO91", "<PJ4/Q9XYZ> Q0ABC R+03", "<PJ4/Q9XYZ> Q0ABC 73"}));
    CHECK_EQ(q.saved.size(), 1u);

    // An expedition says two things in one message.
    Played e;
    e.answer("CQ PJ4/Q9XYZ", "PJ4/Q9XYZ", 3);
    e.turns(2);
    e.hear("Q1AAA RR73; Q0ABC <PJ4/Q9XYZ> -08", 3);
    e.turns(2);
    e.hear("Q0ABC RR73; Q1BBB <PJ4/Q9XYZ> -02", 3);
    CHECK_EQ(e.saved.size(), 1u);
    CHECK_EQ(e.saved[0].received_db, -8);
}
}  // namespace

int main() {
    test_answering();
    test_first_message();
    test_when();
    test_tries();
    test_late_confirmation();
    test_repeats();
    test_read_late();
    test_another_row();
    test_call_cq();
    test_silent();
    test_auto_callers();
    test_auto_cqs();
    test_auto_leaves_alone();
    test_auto_read_late();
    test_auto_gives_way();
    test_auto_tried();
    test_auto_with_cq();
    test_auto_off();
    test_auto_off_while_calling();
    test_untouched();
    test_untouched_just_after_a_turn();
    test_clock_set_back();
    test_limits_when_the_clock_is_set_back();
    test_never_twice_in_a_turn();
    test_long_callsigns();
    return checks_failed();
}
