// What stands on the screen and which callsigns count, without any sound.
#include "check.hpp"
#include "digital/text/callsigns.hpp"
#include "digital/text/page.hpp"
#include "digital/text/squelch.hpp"
#include "digital/text/text_sender.hpp"
#include "digital/text/varicode.hpp"

using namespace ox::digital::text;
using ox::json;

namespace {
void callsigns() {
    for (const char* call : {"Q0ABC", "QQ9XYZ", "Q5A", "2Q0ABC", "3QA0XY", "Q0ABC/P", "QL/Q0ABC",
                             "QL/Q0ABC/P", "Q0ABC/7", "Q0ABC/MM", "Q0ABC/QRP"})
        CHECK(is_callsign(call) || !std::printf("%s\n", call));
    for (const char* word :
         {"",      "/",      "//",   "599",    "5NN",     "CQ",     "73",      "RY", "Q0",
          "0Q",    "TEST",   "IO91", "IO91WM", "Q0ABCDE", "12QABC", "QQQ0ABC", "/P", "Q0ABC/XXXX/YYYY",
          "UR599", "Q0ABC/-"})
        CHECK(!is_callsign(word) || !std::printf("%s\n", word));
    CHECK_EQ(home_call("QL/Q0ABC/P"), "Q0ABC");
    CHECK_EQ(home_call("Q0ABC"), "Q0ABC");
}

std::vector<std::string> found(const std::string& text, float sure = 1,
                               Callsigns calls = Callsigns("Q0ABC")) {
    std::vector<std::string> all;
    for (const char c : text)
        if (const auto call = calls.put(c, sure)) all.push_back(*call);
    if (const auto call = calls.end()) all.push_back(*call);
    return all;
}

using All = std::vector<std::string>;

void which_calls_count() {
    CHECK(found("cq cq de q9xyz") == All{"Q9XYZ"});
    CHECK(found("CQ Q9XYZ K").empty());  // once, and that may be a mistake
    CHECK((found("CQ Q9XYZ Q9XYZ\nQ9XYZ") == All{"Q9XYZ", "Q9XYZ"}));
    CHECK(found("Q0ABC Q0ABC DE Q9XYZ/P PSE K") == All{"Q9XYZ/P"});  // never your own
    CHECK(found("QL/Q0ABC/P QL/Q0ABC/P DE Q0ABC").empty());
    CHECK(found("DE Q9XYZ DE Q9XYZ", 0.3F).empty());
    CHECK(found("DE Q9XYZ", 0.7F).empty());  // less than certain, so it takes a second time
    CHECK(found("DE Q9XYZ Q9XYZ", 0.7F) == All{"Q9XYZ"});
    CHECK(found("CQ DE Q9XYA\bZ K") == All{"Q9XYZ"});
    CHECK(found("DE\nQ9XYZ") == All{"Q9XYZ"});
    CHECK(found(std::string(100'000, 'Q') + "0ABC DE " + std::string(100, '/')).empty());
    CHECK(found("\b\b\b DE \b\b\b").empty());

    // One letter in doubt is enough.
    Callsigns calls("");
    for (const char c : std::string("DE Q9X")) calls.put(c, 1);
    calls.put('Y', 0.2F);
    CHECK(!calls.put('Z', 1) && !calls.end());
    // And after another frequency it begins at nothing.
    for (const char c : std::string("Q9XYZ DE")) calls.put(c, 1);
    calls.forget();
    for (const char c : std::string("Q9XYZ")) calls.put(c, 1);
    CHECK(!calls.end());
}

std::vector<std::string> texts(const Page& page) {
    std::vector<std::string> all;
    for (const json& l : page.lines()) all.push_back(l["text"]);
    return all;
}

void lines() {
    Page p;
    CHECK(p.lines() == json::array());
    p.read(100, "\r\n  CQ CQ de Q9XY");
    p.read(101, "A\bZ k\r\nand another\n\n\n");
    CHECK((texts(p) == All{"CQ CQ de Q9XYZ k", "and another"}));
    CHECK(p.lines()[0] == json({{"time", 100.0},
                                {"text", "CQ CQ de Q9XYZ k"},
                                {"yours", false},
                                {"calls", json::array()},
                                {"hz", nullptr}}));
    p.read(102, "their ");
    p.sent(103, "mine");
    p.read(104, "theirs");
    CHECK((texts(p) == All{"CQ CQ de Q9XYZ k", "and another", "their ", "mine", "theirs"}));
    CHECK_EQ(p.lines()[3]["yours"], true);
    CHECK_EQ(p.lines()[4]["yours"], false);
    p.read(105, " go on");
    p.read(120, "after a while");
    CHECK_EQ(p.lines().size(), 6u);
    // Nothing is taken out of a line that is over.
    p.read(121, "\n\b\b\b");
    CHECK_EQ(texts(p).back(), "after a while");
}

void callsigns_in_lines() {
    Page p;
    p.read(0, "Q9XYZ de old\n");
    p.moved(1, 14'070'000);
    p.read(1, "q9xyz Q9XYZ/P xQ9XYZ\n");
    p.sent(2, "Q9XYZ de Q0ABC\n");
    p.read(3, "de Q9XYZ");
    p.found("Q9XYZ");
    p.found("Q9XYZ");
    p.found("");
    const json lines = p.lines();
    CHECK(lines[0]["calls"].empty());  // somebody on the frequency before
    CHECK(lines[2]["calls"] == json({{0, 5}}));
    CHECK(lines[3]["calls"].empty());
    CHECK(lines[4]["calls"] == json({{3, 5}}));
    p.found("Q9XYZ/P");
    CHECK((p.lines()[2]["calls"] == json({{0, 5}, {6, 7}})));
    // Taken back, it's no callsign any more.
    p.read(4, "\b\b");
    CHECK(p.lines()[4]["calls"].empty());
}

void frequencies() {
    Page p;
    p.moved(1, 14'070'000);
    CHECK(p.lines().empty());  // nothing to keep apart
    p.read(2, "here");
    for (const int64_t hz : {14'071'000, 14'070'150, 10'138'501}) p.moved(3, hz);
    p.read(4, "there");
    CHECK((texts(p) == All{"here", "-- 10.138501 MHz --", "there"}));
    CHECK_EQ(p.lines()[1]["hz"], 10'138'501);
    p.moved(5, 14'070'000);
    CHECK_EQ(texts(p).back(), "-- 14.070 MHz --");
}

// Somebody can send anything, for hours.
void what_nobody_should_send() {
    Page p;
    std::string all;
    for (int c = 1; c < 256; ++c) all += static_cast<char>(c);
    p.read(0, all);
    for (const std::string& t : texts(p))
        for (const char c : t) CHECK(c >= ' ' && c <= '~');
    for (int i = 0; i < 1000; ++i) p.read(i, "no end to this at all ");
    size_t size = 0;
    for (const std::string& t : texts(p)) {
        CHECK(t.size() <= 500);
        size += t.size();
    }
    CHECK(size > 15'000 && size <= 16'000);
    CHECK(json(p.lines()).dump().size() < 25'000);
    for (int i = 0; i < 100'000; ++i) p.read(i, "x\n");
    size_t lines = p.lines().size();
    CHECK(lines <= 1000 || !std::printf("%zu lines\n", lines));
    Page one_word;
    one_word.read(0, std::string(200'000, 'x'));
    CHECK(json(one_word.lines()).dump().size() < 25'000);
}

void the_squelch() {
    Squelch s(Squelch::psk);
    const Letter good{'a', 0.8F, 0.9F}, poor{'b', 0.2F, 0.9F}, doubt{'c', 0.8F, 0.1F},
        early{'d', 0.8F, 0.9F, true};
    CHECK(s.put(good).empty() && s.put(good).empty());
    CHECK_EQ(s.put(good).size(), 3u);  // those that waited are shown, too
    CHECK_EQ(s.put(good).size(), 1u);
    CHECK(s.put(doubt).empty());
    CHECK_EQ(s.put(good).size(), 1u);  // one bad letter doesn't close it
    CHECK(s.put(poor).empty());
    CHECK(!s.is_open());
    for (int i = 0; i < 20; ++i) CHECK(s.put(i % 3 == 2 ? doubt : good).empty());
    s.close();
    CHECK(s.put(early).empty() && s.put(good).empty() && s.put(good).empty());
    CHECK_EQ(s.put(good).size(), 3u);
}
}  // namespace

int main() {
    callsigns();
    which_calls_count();
    lines();
    callsigns_in_lines();
    frequencies();
    what_nobody_should_send();
    the_squelch();
    return checks_failed();
}
