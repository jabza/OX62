// What somebody says in running text, and the messages that are ready to send there.
#include "digital/contacts/running.hpp"

#include "check.hpp"
#include "common/bus.hpp"
#include "digital/contacts/wording.hpp"

using namespace ox::digital::contacts;

namespace {
// Letter by letter, as it comes. calls count when they end, as text/ says.
Spoken last_of(Running& r, const std::string& text, const std::vector<std::string>& calls,
               double time = 1000) {
    std::vector<Spoken> all;
    for (const char c : text) all = r.read(std::string(1, c), calls, time);
    return all.back();
}

void a_report() {
    Running r;
    r.begin("Q0ABC");
    const Spoken s = last_of(r,
                             "Q0ABC de Q9XYZ - gm, tnx for the call, ur rst 589 589, name Karl, loc JO31 - "
                             "Q0ABC de Q9XYZ kn ",
                             {"Q9XYZ"});
    CHECK_EQ(s.from, "Q9XYZ");
    CHECK(s.to_us);
    CHECK_EQ(s.report, "589");
    CHECK_EQ(s.name, "Karl");
    CHECK_EQ(s.grid, "JO31");
    CHECK(!s.goodbye);
}

void not_a_report() {
    for (const char* text :
         {"Q0ABC de Q9XYZ my rig gives 100 w ", "Q0ABC de Q9XYZ it was 599 km ", "Q0ABC de Q9XYZ ur rst 789 ",
          "Q0ABC de Q9XYZ rst 5999 ", "Q0ABC de Q9XYZ rst 5 9 9 ", "Q0ABC de Q9XYZ rst 500 "}) {
        Running r;
        r.begin("Q0ABC");
        CHECK_EQ(last_of(r, text, {"Q9XYZ"}).report, "");
    }
    Running r;
    r.begin("Q0ABC");
    CHECK_EQ(last_of(r, "Q0ABC de Q9XYZ 5NN 5NN bk ", {"Q9XYZ"}).report, "599");
}

void a_callsign_in_doubt() {
    Running r;
    r.begin("Q0ABC");
    const Spoken s = last_of(r, "Q0ABC de Q9XYA rst 589 589 ", {});
    CHECK_EQ(s.from, "");
    CHECK(s.to_us);
    CHECK_EQ(s.report, "589");
}

// "de" and a callsign, which only counts when it comes the second time.
void sure_the_second_time() {
    Running r;
    r.begin("Q0ABC");
    CHECK_EQ(last_of(r, "CQ CQ de Q9XYZ ", {}).from, "");
    CHECK_EQ(last_of(r, "Q9XYZ ", {"Q9XYZ"}).from, "Q9XYZ");
    // Not when somebody else spoke since, or said it of another.
    CHECK_EQ(last_of(r, "Q9XYZ de Q7DEF ", {}).from, "Q9XYZ");
    CHECK_EQ(last_of(r, "CQ CQ ", {}).from, "");
    CHECK_EQ(last_of(r, "tnx Q7DEF ", {"Q7DEF"}).from, "");
}

// What Q9XYZ tells somebody else is no report for us, though he spoke to us just before.
void to_somebody_else() {
    Running r;
    r.begin("Q0ABC");
    std::vector<Spoken> all;
    const auto read = [&](const std::string& text) {
        for (const Spoken& s : r.read(text, {"Q9XYZ", "Q7DEF"}, 1000)) all.push_back(s);
    };
    read("Q0ABC de Q9XYZ tnx, rst 589 589 kn ");
    CHECK(all.back().to_us && all.back().report == "589");
    read("Q7DEF de Q9XYZ rst 339 339 kn ");
    CHECK(!all.back().to_us);
    CHECK_EQ(all.back().report, "339");
    for (const Spoken& s : all) CHECK(!s.to_us || s.report != "339");
    read("Q9XYZ de Q7DEF rst 449 449 kn ");
    CHECK_EQ(all.back().from, "Q7DEF");
    CHECK(!all.back().to_us);
    // And calling anybody isn't calling us.
    read("Q0ABC de Q9XYZ tnx 73 ");
    CHECK(all.back().to_us && all.back().goodbye);
    read("CQ CQ CQ de Q9XYZ Q9XYZ pse k ");
    CHECK(!all.back().to_us);
    CHECK(!all.back().goodbye);
}

void one_message_or_two() {
    Running r;
    r.begin("Q0ABC");
    const int first = last_of(r, "Q0ABC de Q9XYZ rst 589 ", {"Q9XYZ"}, 1000).number;
    CHECK_EQ(last_of(r, "589 name Karl ", {}, 1050).number, first);
    const auto ended = r.end();  // we send
    CHECK_EQ(ended.back().number, first);
    CHECK_EQ(ended.back().name, "Karl");
    CHECK(r.end().size() == 1 && r.end().back().from.empty());  // told once
    CHECK(last_of(r, "Q0ABC de Q9XYZ rst 589 ", {}, 1100).number > first);
    const int later = last_of(r, "589 ", {}, 1110).number;
    CHECK(last_of(r, "qrz? ", {}, 1300).number > later);  // after a silence
}

void a_word_in_pieces() {
    Running r;
    r.begin("Q0ABC");
    r.read("Q0A", {}, 1);
    r.read("BC de Q9X", {}, 2);
    CHECK_EQ(r.read("YZ", {}, 3).back().from, "");  // it may go on
    CHECK_EQ(r.read(" ", {"Q9XYZ"}, 4).back().from, "Q9XYZ");
    r.read("rst 5", {}, 5);
    CHECK_EQ(r.end().back().report, "");
    r.read("Q0ABC de Q9XYZ rst 579", {}, 6);
    CHECK_EQ(r.end().back().report, "579");  // the last word counts without anything after it
}

void hostile() {
    Running r;
    r.begin("Q0ABC");
    unsigned x = 1;
    for (int i = 0; i < 20'000; ++i) {
        std::string text;
        for (int n = 0; n < 9; ++n) text += static_cast<char>((x = x * 1103515245 + 12345) >> 16);
        const auto all = r.read(text, {text}, i);
        CHECK(!all.empty() && all.size() < 200);
        CHECK(all.back().name.size() <= 12 && all.back().report.size() <= 3);
    }
    r.read(std::string(1'000'000, 'A'), {}, 20'000);
    CHECK(!r.end().empty());
}

bool refused(const std::function<void()>& what) {
    try {
        what();
    } catch (const ox::Refused&) {
        return true;
    }
    return false;
}

void ready_messages() {
    const Fill f{"Q0ABC", "Q9XYZ", "599", "IO91WM", "Ada"};
    CHECK_EQ(filled(usual_wording("cq"), f, false), "CQ CQ CQ de Q0ABC Q0ABC Q0ABC pse k");
    CHECK_EQ(filled(usual_wording("answer"), f, false), "Q9XYZ Q9XYZ de Q0ABC Q0ABC Q0ABC kn");
    CHECK_EQ(filled(usual_wording("report"), f, false),
             "Q9XYZ de Q0ABC - tnx for the call, ur rst 599 599, loc IO91WM, name Ada - Q9XYZ de Q0ABC kn");
    CHECK_EQ(filled(usual_wording("report"), f, true),
             "Q9XYZ DE Q0ABC TNX FOR THE CALL, UR RST 599 599, LOC IO91WM, NAME ADA Q9XYZ DE Q0ABC KN");
    // What isn't filled in is left out, with its comma.
    CHECK_EQ(filled(usual_wording("report"), {"Q0ABC", "Q9XYZ", "599", "", ""}, false),
             "Q9XYZ de Q0ABC - tnx for the call, ur rst 599 599 - Q9XYZ de Q0ABC kn");
    CHECK_EQ(filled(usual_wording("report"), {"Q0ABC", "Q9XYZ", "599", "", "Ada"}, false),
             "Q9XYZ de Q0ABC - tnx for the call, ur rst 599 599, name Ada - Q9XYZ de Q0ABC kn");
    CHECK_EQ(filled("{NAME}, hi {TO}", {"Q0ABC", "Q9XYZ", "", "", ""}, false), "hi Q9XYZ");
    // Braces that somebody typed don't go round for ever.
    CHECK_EQ(filled("{MY}", {"{MY}", "", "", "", ""}, false), "{MY}");
    CHECK_EQ(filled("{HELLO}", f, false), "{HELLO}");
    // What we send ourselves is understood as well.
    CHECK_EQ(report_in(filled(usual_wording("report"), f, true)), "599");
    CHECK(says_goodbye(filled(usual_wording("goodbye"), f, false)));
    CHECK(!says_goodbye(filled(usual_wording("report"), f, false)));

    CHECK_EQ(js8_text("snr", "Q9XYZ", "-12"), "Q9XYZ SNR -12");
    CHECK_EQ(js8_text("hearing?", "Q9XYZ", "-12"), "Q9XYZ HEARING?");
    CHECK(refused([] { js8_text("smoke", "Q9XYZ", ""); }));
    CHECK(refused([] { usual_wording("smoke"); }));
    CHECK_EQ(one_line("  a\nb\tc  "), "a b c");
    CHECK_EQ(one_line(std::string(200, 'a')).size(), 200u);
    CHECK(refused([] { one_line(std::string(201, 'a')); }));
    CHECK_EQ(likely_after("cq"), "report");
    CHECK_EQ(likely_after("answer"), "report");
    CHECK_EQ(likely_after("report"), "goodbye");
    CHECK_EQ(likely_after("goodbye"), "cq");
}
}  // namespace

int main() {
    a_report();
    not_a_report();
    a_callsign_in_doubt();
    sure_the_second_time();
    to_somebody_else();
    one_message_or_two();
    a_word_in_pieces();
    hostile();
    ready_messages();
    return checks_failed();
}
