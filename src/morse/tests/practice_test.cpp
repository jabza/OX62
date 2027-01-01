// The lessons with their sound, on a real PipeWire and a pretend radio: nothing plays before the transmitter
// is off, whatever goes away in the middle, and the key is read.
#include <algorithm>
#include <cmath>
#include <map>

#include "pretend.hpp"
#include "sound/ears.hpp"

using namespace ox::morse;
using ox::Ears, ox::ears_rate, ox::json;

namespace {
// The notes in a piece of sound, as text. Only for clean ones: a mark is where the tone is.
std::string read_notes(const std::vector<float>& sound, double wpm) {
    std::map<std::string, std::string> known;
    for (const ox::MorseSign& s : ox::morse_signs()) known.emplace(s.code, s.text);
    const auto dot = static_cast<size_t>(1.2 / wpm * ears_rate);
    std::string text, code;
    size_t mark = 0, rest = 0;
    const auto letter = [&] {
        if (!code.empty()) text += known.contains(code) ? known[code] : "?";
        code.clear();
    };
    for (size_t at = 0; at + 96 <= sound.size(); at += 96) {
        const bool on = std::any_of(sound.begin() + static_cast<ptrdiff_t>(at),
                                    sound.begin() + static_cast<ptrdiff_t>(at) + 96,
                                    [](float x) { return std::fabs(x) > 0.004f; });
        if (on) {
            if (rest > 2 * dot) letter();
            rest = 0;
            mark += 96;
        } else {
            if (mark > dot / 2) code += mark > 2 * dot ? '-' : '.';
            mark = 0;
            rest += 96;
        }
    }
    letter();
    return text;
}

struct School : Bench {
    explicit School(const json& kept = nullptr) : Bench(kept), ears(loop, "ox62.speaker") {
        mark = ears.count();
    }
    void open(const std::string& lesson) {
        CHECK_EQ(display.change("practice_open"), "");
        CHECK_EQ(display.change("lesson", {{"name", lesson}}), "");
        CHECK(until(2000, [&] { return radio.state["tone_only"] == true; }));
        rest(50);
    }
    bool doing(const std::string& what, int limit_ms = 12'000) {
        return is("practice", "doing", what, limit_ms);
    }
    // What was played since the last time.
    std::vector<float> played() {
        rest(150);
        const auto all = ears.heard();
        std::vector<float> now(all.begin() + static_cast<ptrdiff_t>(mark), all.end());
        mark = all.size();
        return now;
    }
    bool silent() { return ox::loud_part(played(), 0.001f).length() == 0; }

    Ears ears;
    size_t mark = 0;
};

void letters() {
    School s;
    CHECK_EQ(s.display.change("start"), "Open a lesson first.");
    Person mcp(s.loop, "Mcp");
    CHECK(mcp.change("practice_open") != "");
    s.open("letters");
    CHECK_EQ(s.radio.last("borrow"),
             (json{{"why", "Practice"}, {"touch", "share"}, {"speaker", false}, {"no_sending", true}}));
    CHECK_EQ(s.radio.count("tune"), 0);  // it's in a ham band, in Morse
    CHECK_EQ(s.display.change("lesson", {{"name", "smoke"}}), "There is no lesson with that name.");
    CHECK_EQ(s.look("practice", "lesson"), "letters");
    CHECK_EQ(s.display.change("at_a_time", {{"n", 2}}), "");
    CHECK_EQ(s.display.change("wpm", {{"wpm", 25}}), "");
    s.played();
    CHECK_EQ(s.display.change("start"), "");
    CHECK(s.doing("your_turn"));
    const std::string group = s.look("practice", "played");
    CHECK_EQ(group.size(), 2u);
    const auto sound = s.played();
    CHECK_EQ(read_notes(sound, 25), group);
    const auto loud = ox::loud_part(sound, 0.004f);
    CHECK(ox::level_of(std::span(sound).subspan(loud.from, loud.length()), 600) >
          3 * ox::level_of(std::span(sound).subspan(loud.from, loud.length()), 700));

    // Your key: right, and the next one comes by itself.
    s.radio.by_hand(group, 25);
    CHECK(s.doing("right", 6000));
    CHECK_EQ(s.look("practice", "answer"), group);
    CHECK_EQ(s.look("practice", "answer_ok"), json::array({true, true}));
    const json fast = s.look("practice", "your_wpm");  // never one that is only expected
    CHECK(fast.is_null() || std::abs(fast.get<int>() - 25) <= 2);
    CHECK_EQ(s.display.look("scores").at("today").at("right"), 1);
    CHECK(s.until(1000, [&] {
        return s.settings.kept.is_object() && s.settings.kept["practice"]["today"]["right"] == 1;
    }));
    CHECK(s.doing("your_turn"));
    // Wrong: what was played, and your key.
    s.radio.by_hand("E T", 25);
    CHECK(s.doing("wrong", 6000));
    CHECK_EQ(s.look("practice", "right"), 1);
    CHECK_EQ(s.look("practice", "tried"), 2);
    CHECK_EQ(s.look("practice", "notice"), nullptr);

    CHECK_EQ(s.display.change("stop"), "");
    CHECK(s.doing("stopped"));
    s.played();
    s.rest(1500);
    CHECK(s.silent());
    CHECK_EQ(s.display.change("practice_close"), "");
    CHECK(s.until(1000, [&] { return s.radio.state["borrowed"].is_null(); }));
    CHECK_EQ(s.radio.last("give_back")["stay"], false);
    CHECK_EQ(s.radio.last("give_back")["alone"], false);
    CHECK_EQ(s.radio.count("morse"), 0);
    CHECK_EQ(s.look("reading", "on"), false);
}

// From 9.5 MHz it goes into a ham band, where the chip gives the key a tone. Then back.
void not_in_a_ham_band() {
    School s;
    s.radio.tune({{"hz", 9'500'000}, {"mode", "am"}});
    s.radio.tell();
    s.rest(50);
    s.open("free");
    CHECK(s.until(1000, [&] { return s.radio.hz() != 9'500'000; }));
    bool inside = false;
    for (const json& b : s.radio.may_send)
        inside |= s.radio.hz() >= b["from_hz"] && s.radio.hz() <= b["to_hz"];
    CHECK(inside);
    CHECK_EQ(s.radio.state["mode"], "cw");
    CHECK_EQ(s.display.change("start"), "Just key. There is nothing to start.");
    s.radio.by_hand("PARIS 73", 26);  // KEY says 18, and it's a paddle
    CHECK(s.until(3000, [&] { return s.look("practice", "text") == "PARIS 73 "; }));
    const json fast = s.look("practice", "your_wpm");
    CHECK(fast.is_number() && std::abs(fast.get<int>() - 26) <= 2);
    CHECK_EQ(s.display.change("text_clear"), "");
    CHECK_EQ(s.look("practice", "text"), "");
    CHECK_EQ(s.display.change("practice_close"), "");
    CHECK(s.until(1000, [&] { return s.radio.hz() == 9'500'000; }));
    CHECK_EQ(s.radio.state["mode"], "am");
}

// A hand does what it heard, whatever KEY says: also with the first letter.
void a_straight_key() {
    School s;
    s.settings.set({{"morse.key", "straight"}, {"morse.wpm", 40}});
    s.open("letters");
    s.display.change("at_a_time", {{"n", 1}});
    s.display.change("level", {{"n", 2}});  // K and M
    s.display.change("wpm", {{"wpm", 12}});
    for (int right = 1; right <= 2; ++right) {
        if (right == 1) CHECK_EQ(s.display.change("start"), "");
        CHECK(s.doing("your_turn"));
        s.radio.by_hand(s.look("practice", "played"), 12);
        CHECK(s.doing("right", 5000));
        CHECK_EQ(s.look("practice", "right"), right);
    }
}

// What is played is hidden, so the ears have to read it.
void copying() {
    School s;
    s.open("copying");
    s.display.change("at_a_time", {{"n", 1}});
    s.display.change("level", {{"n", 40}});
    s.display.change("wpm", {{"wpm", 30}});
    s.played();
    CHECK_EQ(s.display.change("start"), "");
    CHECK(s.doing("your_turn"));
    CHECK(s.look("practice", "played").is_null() && s.look("practice", "code").is_null());
    const std::string one = read_notes(s.played(), 30);
    CHECK_EQ(one.size(), 1u);
    CHECK_EQ(s.display.change("type", {{"character", one}}), "");
    CHECK(s.doing("right", 500));
    CHECK(s.doing("your_turn"));
    s.played();
    CHECK_EQ(s.display.change("done"), "");
    CHECK(s.doing("waiting", 500));
    CHECK_EQ(s.display.change("again"), "");
    s.rest(2500);
    CHECK_EQ(s.look("practice", "played"), read_notes(s.played(), 30));
    CHECK_EQ(s.look("practice", "doing"), "waiting");
    CHECK_EQ(s.display.change("scores_clear", {{"lesson", "copying"}}), "");
    CHECK_EQ(s.display.change("scores_clear", {{"lesson", "free"}}), "");
    CHECK(s.display.change("scores_clear", {{"lesson", "x"}}) != "");
}

void callsigns() {
    School s;
    s.open("callsigns");
    s.display.change("wpm", {{"wpm", 40}});
    s.played();
    CHECK_EQ(s.display.change("start"), "");
    CHECK(s.doing("your_turn"));
    CHECK_EQ(s.radio.last("receive")["morse.wpm"], 40);  // a paddle keys as fast
    const std::string call = read_notes(s.played(), 40);
    CHECK(call.size() >= 4);
    s.radio.by_hand(call, 40);
    CHECK(s.doing("right", 5000));
    CHECK_EQ(s.look("practice", "next_wpm"), 41);
    CHECK_EQ(s.display.look("scores").at("run").at("score"), static_cast<int>(call.size()) * 40);
    CHECK_EQ(s.display.change("your_key", {{"which", "key"}}), "");
    CHECK(s.until(1000, [&] { return s.radio.last("receive")["morse.wpm"] == 18; }));  // as on KEY
    CHECK(s.display.change("your_key", {{"which", "x"}}) != "");
    CHECK_EQ(s.look("practice", "your_key"), "key");
}

// ---- The transmitter

void no_note_before_it_is_safe() {
    School s;
    s.radio.gets_safe = false;
    CHECK_EQ(s.display.change("practice_open"), "");
    CHECK_EQ(s.display.change("start"), "Wait a moment. The radio is switching its transmitter off.");
    CHECK(s.until(5000, [&] { return s.look("practice", "notice").is_string(); }));
    CHECK_EQ(s.look("practice", "notice"),
             "This lesson can't start: the radio didn't switch its transmitter off.");
    CHECK(s.display.change("start") != "");
    CHECK(s.silent());

    // It says so after all, and then it's off no more in the middle of a group.
    s.radio.set({{"tone_only", true}});
    CHECK(s.is("practice", "notice", nullptr));
    s.display.change("at_a_time", {{"n", 5}});
    CHECK_EQ(s.display.change("start"), "");
    CHECK(s.until(3000, [&] { return ox::loud_part(s.ears.heard(), 0.004f).length() > 0; }));
    s.radio.set({{"tone_only", false}});
    s.rest(200);
    s.played();
    CHECK(s.doing("stopped", 200));
    s.rest(2000);
    CHECK(s.silent());

    // Radio itself is gone.
    s.radio.set({{"tone_only", true}});
    s.rest(50);
    CHECK_EQ(s.display.change("start"), "");
    s.rest(1300);
    s.radio.away();
    s.rest(200);
    s.played();
    CHECK(s.doing("stopped", 200));
    s.rest(1500);
    CHECK(s.silent());
    // It's back, and is asked for the same again.
    const int asked = s.radio.count("borrow");
    s.radio.gets_safe = true;
    s.radio.back();
    CHECK(s.until(1000, [&] { return s.radio.count("borrow") == asked + 1; }));
    CHECK_EQ(s.radio.last("borrow")["no_sending"], true);
    CHECK_EQ(s.radio.count("morse"), 0);
}

// Chat and a lesson are never open at once, and a screen that goes takes its own with it.
void one_at_a_time() {
    School s;
    Person web(s.loop, "Web");
    CHECK_EQ(web.change("practice_open"), "");
    CHECK(s.is("practice", "open", true));
    CHECK_EQ(s.display.send("say", {{"text", "TEST"}}), "Open Chat first.");
    CHECK_EQ(s.display.listen("chat_open"), "");
    CHECK(s.is("practice", "open", false));
    CHECK_EQ(s.look("chat", "open"), true);
    CHECK_EQ(s.radio.last("borrow")["why"], "Chat");
    CHECK_EQ(s.display.change("practice_close"), "");  // that isn't what is open
    CHECK_EQ(s.look("chat", "open"), true);
    {
        Person other(s.loop, "Activity");
        CHECK_EQ(other.change("practice_open"), "");
        CHECK(s.is("practice", "open", true));
        // Or what Chat gives back is taken for what this one does.
        CHECK(s.until(3000, [&] { return s.radio.last("borrow")["why"] == "Practice"; }));
    }
    CHECK(s.is("practice", "open", false));
    CHECK(s.until(1000, [&] { return s.radio.state["borrowed"].is_null(); }));
    CHECK_EQ(s.radio.last("give_back")["alone"], true);  // so that Radio keeps a hand on the key off the air
    // It was lent, and then it can't go to where the key has a tone.
    s.radio.set({{"hz", 9'650'000}, {"mode", "am"}});
    s.radio.refuses["tune"] = "The radio can't tune there.";
    const int given_back = s.radio.count("give_back");
    CHECK_EQ(s.display.change("practice_open"), "");
    CHECK(s.until(1000, [&] { return s.radio.count("give_back") == given_back + 1; }));
    CHECK_EQ(s.radio.last("give_back")["alone"], true);
    CHECK_EQ(s.news(), "The radio can't tune there.");
    s.radio.refuses.clear();
    // The radio lends nothing now.
    s.radio.lends = "Scanner has the radio.";
    CHECK_EQ(s.display.change("practice_open"), "");
    CHECK(s.is("practice", "open", false));
    CHECK_EQ(s.news(), "Scanner has the radio.");
}

// The speaker is ours until Sound has seen the end, and a key that says nothing.
void waits_for_the_speaker() {
    School s(
        {{"practice", {{"lesson", "letters"}, {"wpm", 30}, {"letters", {{"level", 9}, {"at_a_time", 1}}}}},
         {"your_key", "key"}});
    CHECK_EQ(s.look("practice", "level"), 9);
    CHECK_EQ(s.look("practice", "your_key"), "key");
    s.open("letters");
    s.radio.set({{"speaker", "linux"}});
    CHECK_EQ(s.display.change("start"), "");
    CHECK(s.until(4000, [&] { return !read_notes(s.ears.heard(), 30).empty(); }));
    CHECK_EQ(s.look("practice", "doing"), "playing");
    s.rest(500);
    s.radio.set({{"speaker", "receiver"}});
    s.rest(150);  // Radio has said so, and the chip doesn't know yet: the first dash would be half a dash
    CHECK_EQ(s.look("practice", "doing"), "playing");
    CHECK(s.doing("your_turn", 500));
    CHECK(s.until(22'000,
                  [&] { return s.look("practice", "notice") == "No key heard. Is it plugged into KEY?"; }));
}
}  // namespace

int main(int argc, char** argv) {
    lay_out_the_data(NARROW, WORDS);
    const std::vector<std::pair<std::string, void (*)()>> all{
        {"letters", letters},
        {"not_in_a_ham_band", not_in_a_ham_band},
        {"copying", copying},
        {"callsigns", callsigns},
        {"no_note_before_it_is_safe", no_note_before_it_is_safe},
        {"one_at_a_time", one_at_a_time},
        {"a_straight_key", a_straight_key},
        {"waits_for_the_speaker", waits_for_the_speaker}};
    const size_t quick = 6;  // the others only by their name
    for (size_t i = 0; i < all.size(); ++i)
        if (argc < 2 ? i < quick : std::find(argv + 1, argv + argc, all[i].first) != argv + argc)
            all[i].second();
    return checks_failed();
}
