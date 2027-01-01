// The text of both sides, and a message in plain English.
#include <string>
#include <vector>

#include "check.hpp"
#include "morse/plain_english.hpp"
#include "morse/transcript.hpp"

using namespace ox;
using namespace ox::morse;
namespace {
Line line(uint64_t number, int64_t time, const std::string& text, size_t sure, std::vector<Call> calls = {}) {
    Line l;
    l.number = number;
    l.time = time;
    l.text = text;
    l.sure = sure;
    l.calls = std::move(calls);
    return l;
}
std::string all_of(const json& lines) {
    std::string text;
    for (const json& l : lines)
        text += (l.at("yours").get<bool>() ? ">" : "") + l.at("text").get<std::string>() + "|";
    return text;
}

// ---- Transcript

void both_sides() {
    Transcript t;
    t.theirs({line(1, 100, "CQ CQ DE Q0A", 9)});
    CHECK_EQ(t.all()[0]["sure"], 9);
    t.theirs({line(1, 100, "CQ CQ DE Q0ABC K", 16)});
    CHECK_EQ(all_of(t.all()), "CQ CQ DE Q0ABC K|");
    for (const char* letter : {" ", "Q", "0", "A", "B", "C", " ", " ", "D", "E"}) t.ours(letter, 110);
    CHECK_EQ(all_of(t.all()), "CQ CQ DE Q0ABC K|>Q0ABC DE|");
    // Four seconds of silence begin a new line of yours, and an end does.
    t.ours("K", 114);
    t.ours_ended();
    t.ours("K", 115);
    CHECK_EQ(all_of(t.all()), "CQ CQ DE Q0ABC K|>Q0ABC DE|>K|>K|");
}

// The reader is some seconds behind, and you may already have begun.
void what_comes_late() {
    Transcript t;
    t.theirs({line(1, 100, "CQ", 2)});
    t.ours("R", 109);
    t.theirs({line(1, 100, "CQ K", 4), line(2, 105, "PSE K", 5)});
    CHECK_EQ(all_of(t.all()), "CQ K|PSE K|>R|");
    t.theirs({line(1, 100, "CQ K", 4), line(2, 105, "PSE K", 5), line(3, 120, "TU", 2)});
    CHECK_EQ(all_of(t.all()), "CQ K|PSE K|>R|TU|");
}

void only_what_is_sure_stays() {
    Transcript t;
    t.theirs({line(1, 100, "CQ DE Q0", 5), line(2, 110, "E", 0)});
    t.theirs({line(1, 100, "CQ DE Q0", 5)});  // the E was none
    CHECK_EQ(all_of(t.all()), "CQ DE Q0|");
    t.begin_box();
    CHECK_EQ(all_of(t.all()), "CQ DE|");
    CHECK_EQ(all_of(t.box()), "");
    t.theirs({line(4, 130, "TEST", 4)});
    CHECK_EQ(all_of(t.all()), "CQ DE|TEST|");
    CHECK_EQ(all_of(t.box()), "TEST|");
    t.clear();
    CHECK_EQ(all_of(t.all()), "");
}

void not_without_end() {
    Transcript t;
    for (int i = 0; i < 400; ++i)
        t.theirs({line(static_cast<uint64_t>(i + 1), 100 + i, std::string(99, 'E'), 99)}), t.begin_box();
    size_t sum = 0;
    for (const json& l : t.all()) sum += l.at("text").get<std::string>().size();
    CHECK(sum <= Transcript::most && sum > Transcript::most - 100);
    // One who never pauses: the lines of yours end somewhere too, and the box takes only what it can show.
    for (int i = 0; i < 2000; ++i) t.ours("E", 1000 + i / 10);
    CHECK(t.all().back().at("text").get<std::string>().size() <= 400);
    CHECK(t.box().size() <= 2);
}

void calls_that_were_heard() {
    Transcript t;
    t.theirs({line(1, 100, "CQ DE Q0ABC Q0ABC", 17, {{6, 5, true}, {12, 5, true}}),
              line(2, 120, "Q0ABC DE 1Q0ABC", 15, {{0, 5, false}, {9, 6, true}})});
    const auto all = t.calls_since(0);
    if (!CHECK_EQ(all.size(), 2u)) return;
    CHECK_EQ(all[0].call, "Q0ABC");
    CHECK_EQ(all[0].times, 2);
    CHECK_EQ(all[1].call, "1Q0ABC");
    CHECK_EQ(all[1].time, 120);
    CHECK_EQ(t.calls_since(110).size(), 1u);
}

// ---- Plain English. The ten of the design, and what else there is.

const PlainEnglish english(WORDS);

void the_ten() {
    const std::vector<std::string> names{"HANS", "SAM"};
    const std::vector<std::pair<std::string, std::string>> ten{
        {"N0CALL DE DL0CALL GE TNX FER CALL UR RST 579 579 NAME HANS QTH BERLIN HW? N0CALL DE DL0CALL K",
         "Good evening, thanks for the call, your report is 579, name Hans, place Berlin, how do you hear "
         "me?"},
        {"R R TNX HANS 73 N0CALL DE DL0CALL E E", "Received, thanks Hans, best wishes"},
        {"N0CALL DE OK0CALL = GM DR OM = TNX FER CALL = UR RST 599 599 = QTH NR PRAHA PRAHA = OP PETR PETR = "
         "HW "
         "CPY? AR N0CALL DE OK0CALL KN",
         "Good morning dear friend, thanks for the call, your report is 599, place near Praha, name Petr, "
         "how do "
         "you hear me?"},
        {"BK R R FB SAM TNX RPT RIG X6200 PWR 5W ANT DIPOLE UP 10M WX RAIN TEMP 12C BK",
         "Received, very good Sam, thanks for the report, radio X6200, power 5W, antenna dipole up 10M, "
         "weather "
         "rain, temperature 12C"},
        {"UR 5NN 5NN TU 73 EE", "Your report is 599, thank you, best wishes"},
        {"TU FER CALL UR 559 559 QSB IN KIEL BK",
         "Thank you for the call, your report is 559, the signal comes and goes in kiel"},
        {"PSE AGN UR NAME? BK", "Please say again, your name?"},
        {"SRI QRM PSE RPT RST K", "Sorry, other stations disturb, please repeat, report"},
        {"VIELEN DANK FUER DEN ANRUF RST 589 NAME KARL QTH HAMBURG K",
         "Vielen dank fuer den anruf, report 589, name Karl, place Hamburg"},
        {"CUL OM ES GL 73 SK", "See you later friend and good luck, best wishes"}};
    for (const auto& [morse, want] : ten) CHECK_EQ(english.of(morse, names), want);
}

void nothing_to_say() {
    for (const char* morse : {"", " ", "K", "CQ CQ DE Q0ABC K", "CQ TEST DE Q0ABC", "Q0ABC DE 1Q0ABC K",
                              "1Q0ABC 1Q0ABC", "DE DE DE"})
        CHECK_EQ(english.of(morse), "");
}

void strange_ones() {
    CHECK_EQ(PlainEnglish().of("UR NAME HW"),
             "Ur name hw");  // without its list it knows nothing, and says so
    for (const std::string& odd :
         {std::string("?????"), std::string(3000, 'E'), std::string("= = = ="), std::string("<?> <AR> <?>"),
          std::string("NAME NAME NAME NAME NAME QTH QTH")})
        CHECK(english.of(odd).size() < 1000);
    bool threw = false;
    try {
        PlainEnglish("/nowhere");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}
}  // namespace

int main() {
    both_sides();
    what_comes_late();
    only_what_is_sure_stays();
    not_without_end();
    calls_that_were_heard();
    the_ten();
    nothing_to_say();
    strange_ones();
    return checks_failed();
}
