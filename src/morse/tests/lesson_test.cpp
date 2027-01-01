// The four lessons on a clock of their own: an evening of them in a moment.
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <random>
#include <string>
#include <vector>

#include "check.hpp"
#include "morse/lesson.hpp"

using namespace ox;
using namespace ox::morse;

namespace ox::morse {
std::ostream& operator<<(std::ostream& o, Lesson::Doing d) {
    return o << name_of(d);
}
}  // namespace ox::morse

namespace {
using Kind = Lesson::Kind;
using Doing = Lesson::Doing;

Random dice() {
    return [engine = std::make_shared<std::mt19937>(62)](int n) {
        return std::uniform_int_distribution<int>(0, n - 1)(*engine);
    };
}

// Somebody who takes the lesson. What is played takes half a second here.
struct Pupil {
    Lesson lesson{dice()};
    int64_t now = 0, today = 20'000;
    std::string sounds;  // what is being played, or was last
    int wpm = 0, plays = 0;

    explicit Pupil(Kind kind) { lesson.choose(kind); }
    void wait(int64_t ms) {
        for (const int64_t end = now + ms; now < end;) {
            now += 10;
            lesson.time_is(now, today);
            if (const auto p = lesson.take_play()) sounds = p->text, wpm = p->wpm, ++plays, ends = now + 500;
            if (ends && now >= *ends) ends.reset(), lesson.played(now);
        }
    }
    bool wait_for(Doing doing, int64_t limit = 10'000) {
        for (const int64_t end = now + limit; now < end && lesson.doing() != doing;) wait(10);
        return CHECK_EQ(lesson.doing(), doing);
    }
    void key(const std::string& text) {
        for (const char c : text) lesson.keyed(std::string(1, c), now);
    }
    void type(const std::string& text) {
        for (const char c : text) lesson.type(std::string(1, c), now);
    }
    json look(const char* what) const { return lesson.look().at(what); }
    std::optional<int64_t> ends;
};
template <class Fn>
std::string refused(Fn fn) {
    try {
        fn();
    } catch (const Refused& no) {
        return no.what();
    }
    return "";
}

// ---- Learn the letters

void letters() {
    Pupil p(Kind::letters);
    p.lesson.set_at_a_time(3);
    CHECK_EQ(p.lesson.doing(), Doing::stopped);
    p.lesson.start(p.now);
    p.wait(900);
    CHECK_EQ(p.plays, 0);  // the hand is still on the knob
    CHECK_EQ(p.look("played"), json());
    p.wait(200);
    CHECK_EQ(p.plays, 1);
    CHECK_EQ(p.wpm, 15);
    CHECK_EQ(p.sounds.size(), 3u);
    CHECK_EQ(p.look("played"), p.sounds);  // stays visible, to learn it
    CHECK(!p.lesson.wants_the_key());
    p.key("KKK");  // while it still plays nothing counts
    CHECK_EQ(p.look("answer"), "");
    p.wait_for(Doing::your_turn);
    p.key(p.sounds);
    CHECK_EQ(p.lesson.doing(), Doing::right);
    CHECK_EQ(p.look("right"), 1);
    CHECK_EQ(p.look("tried"), 1);
    CHECK_EQ(p.look("answer_ok"), json::array({true, true, true}));
    p.wait(900);
    CHECK_EQ(p.plays, 1);
    p.wait(200);
    CHECK_EQ(p.plays, 2);  // one second after a right answer

    p.wait_for(Doing::your_turn);
    p.key("E<");
    p.lesson.keyed("<?>", p.now);
    CHECK_EQ(p.lesson.doing(), Doing::wrong);
    CHECK_EQ(p.look("answer"), "E<<?>");
    p.wait(2400);
    CHECK_EQ(p.plays, 2);
    p.wait(200);
    CHECK_EQ(p.plays, 3);  // and 2.5 after a wrong one
    CHECK_EQ(p.look("last_ten"), 1);
}

void ends_of_an_answer() {
    Pupil p(Kind::letters);
    p.lesson.set_at_a_time(3);
    p.lesson.start(p.now);
    p.wait_for(Doing::your_turn);
    p.key(p.sounds.substr(0, 2) + " ");  // a word space
    CHECK_EQ(p.lesson.doing(), Doing::wrong);
    const json ok = p.look("played_ok");
    CHECK(ok[0] == true && ok[1] == true && ok[2] == false);  // one missed costs its own place only
    p.wait_for(Doing::your_turn);
    p.key(" ");  // not before the first letter
    CHECK_EQ(p.lesson.doing(), Doing::your_turn);
    p.wait(60'000);  // whoever thinks may think
    CHECK_EQ(p.lesson.doing(), Doing::your_turn);
    CHECK(p.lesson.nothing_keyed_for(20'000, p.now));
    p.key(p.sounds.substr(0, 1));
    CHECK(!p.lesson.nothing_keyed_for(20'000, p.now));
    p.wait(2900);
    CHECK_EQ(p.lesson.doing(), Doing::your_turn);
    p.wait_for(Doing::wrong, 3000);  // a silence
    // Somebody who keys at 5 wpm has dashes longer than the silence of somebody who keys at 15.
    p.lesson.key_wpm(5);
    p.wait_for(Doing::your_turn);
    p.key(p.sounds.substr(0, 1));
    p.wait(7000);
    CHECK_EQ(p.lesson.doing(), Doing::your_turn);
}

void stop_and_again() {
    Pupil p(Kind::letters);
    CHECK_EQ(refused([&] { p.lesson.again(0); }), "Nothing was played yet.");
    p.lesson.start(p.now);
    p.wait_for(Doing::your_turn);
    const std::string first = p.sounds;
    p.lesson.again(p.now);
    CHECK_EQ(p.look("played"), first);  // what is on the screen stays there
    p.wait_for(Doing::your_turn);
    CHECK_EQ(p.plays, 2);
    CHECK_EQ(p.sounds, first);
    p.lesson.stop();
    CHECK_EQ(p.look("tried"), 0);  // an unfinished one doesn't count
    CHECK_EQ(p.look("played"), json());
    p.wait(10'000);
    CHECK_EQ(p.plays, 2);
    CHECK_EQ(p.lesson.scores().at("today").at("tries"), 0);

    p.lesson.start(p.now);
    p.wait_for(Doing::your_turn);
    p.key(p.sounds);
    p.lesson.again(p.now);  // once more, after the answer: it comes again and then goes on
    p.wait(1300);
    CHECK_EQ(p.plays, 4);
    CHECK_EQ(p.lesson.doing(), Doing::right);
    p.wait(3000);
    CHECK_EQ(p.plays, 5);
    CHECK_EQ(p.look("tried"), 1);
}

void nine_of_ten() {
    Pupil p(Kind::letters);
    p.lesson.start(p.now);
    const auto answer = [&](bool right) {
        p.wait_for(Doing::your_turn);
        p.key(right ? p.sounds : "E");
    };
    answer(false), answer(false);
    for (int i = 0; i < 8; ++i) answer(true);
    CHECK_EQ(p.look("level"), 2);
    CHECK(!p.lesson.take_news());
    answer(true);
    CHECK_EQ(p.look("level"), 3);
    CHECK_EQ(p.lesson.take_news().value_or(""), "New character: R.");
    CHECK_EQ(p.look("last_ten"), 0);
    CHECK_EQ(p.look("next_character"), "S");
    for (int i = 0; i < 9; ++i) answer(true);
    CHECK_EQ(p.look("level"), 3);
    p.lesson.set_level(4);  // by hand begins the ten again
    answer(true);
    CHECK_EQ(p.look("level"), 4);
    p.lesson.set_level(99);
    CHECK_EQ(p.look("level"), 40);
    CHECK_EQ(p.look("next_character"), json());
    for (int i = 0; i < 12; ++i) answer(true);
    CHECK_EQ(p.look("level"), 40);
    p.lesson.set_level(-3);
    CHECK_EQ(p.look("level"), 2);
}

// What is hard comes more often, and the newest one in three at first.
void what_comes_up() {
    Scores s;
    const Random random = dice();
    const auto count = [&](int level) {
        std::map<char, int> n;
        for (int i = 0; i < 3000; ++i) ++n[s.pick(level, 1, random)[0]];
        return n;
    };
    auto n = count(5);
    CHECK(n['U'] > 1200 && n['U'] < 1600);  // a third, and its share of the rest
    for (int i = 0; i < 20; ++i)
        for (const char c : std::string("KMRSU"))
            s.group(places_of(std::string(1, c)),
                    checked({std::string(1, c)}, {c == 'R' ? "E" : std::string(1, c)}));
    n = count(5);
    CHECK(n['R'] > 2400);  // 210 of 250
    CHECK(n['U'] < 250);
    CHECK_EQ(s.pick(40, 5, random).size(), 5u);
}

// ---- Write what you hear

void copying() {
    Pupil p(Kind::copying);
    p.lesson.set_at_a_time(4);
    p.lesson.start(p.now);
    p.wait(1100);
    CHECK_EQ(p.look("played"), json());  // hidden
    CHECK_EQ(p.look("places"), 4);
    p.type("k");  // while it still plays
    p.lesson.rub_out();
    p.lesson.rub_out();
    CHECK_EQ(refused([&] { p.type("Ä"); }), "The lesson has no such character.");
    CHECK_EQ(refused([&] { p.lesson.type("", 0); }), "The lesson has no such character.");
    p.type(p.sounds.substr(0, 3));
    p.wait_for(Doing::your_turn);
    CHECK_EQ(p.look("code"), json());
    CHECK_EQ(p.look("answer"), p.sounds.substr(0, 3));
    p.wait(300'000);  // no silence ends it
    CHECK_EQ(p.lesson.doing(), Doing::your_turn);
    p.type(p.sounds.substr(3));
    CHECK_EQ(p.lesson.doing(), Doing::right);
    CHECK_EQ(p.look("played"), p.sounds);

    p.wait_for(Doing::your_turn);
    p.type("E");
    p.lesson.done(p.now);
    CHECK_EQ(p.lesson.doing(), Doing::waiting);  // for the person
    const int before = p.plays;
    p.wait(60'000);
    CHECK_EQ(p.plays, before);
    p.type("K");  // too late
    CHECK_EQ(p.look("answer"), "E");
    p.lesson.again(p.now);
    p.wait(1100);
    CHECK_EQ(p.plays, before + 1);
    CHECK_EQ(p.lesson.doing(), Doing::waiting);
    p.lesson.done(p.now);
    p.wait(1100);
    CHECK_EQ(p.plays, before + 2);
    // All of it typed while it still plays: judged when that has ended.
    p.type(p.sounds);
    CHECK_EQ(p.lesson.doing(), Doing::playing);
    p.wait_for(Doing::right);
    p.wait(1100);
    p.type(p.sounds.substr(0, 1));
    p.lesson.done(p.now);
    CHECK_EQ(p.lesson.doing(), Doing::playing);
    p.wait_for(Doing::waiting, 600);
    p.key("K");  // the key isn't for this one
    CHECK_EQ(p.look("answer"), p.sounds.substr(0, 1));
    CHECK_EQ(refused([&] { Pupil(Kind::letters).type("K"); }), "Answer with your key.");
}

// ---- The callsign game

void callsigns() {
    Pupil p(Kind::callsigns);
    p.lesson.set_wpm(20);
    p.lesson.start(p.now);
    int score = 0, wpm = 20, best = 0;
    for (int i = 0; i < 50; ++i) {
        p.wait_for(Doing::your_turn);
        CHECK_EQ(p.look("played"), json());
        CHECK_EQ(p.wpm, wpm);
        const bool right = i % 5;
        if (right) {
            p.key(p.sounds.substr(0, 2) + " " + p.sounds.substr(2));  // a pause in it isn't its end
            score += static_cast<int>(p.sounds.size()) * wpm;
            best = std::max(best, wpm);
        } else {
            p.key("E");
            p.wait(5000);
        }
        CHECK_EQ(p.look("played"), p.sounds);
        wpm = std::min(50, wpm + (right ? 1 : -1));
        if (i == 9) {
            p.lesson.set_wpm(12);  // the speed of the next one
            CHECK_EQ(p.look("next_wpm"), 12);
            CHECK(p.look("wpm") != 12);
            wpm = 12;
        }
    }
    CHECK_EQ(p.lesson.doing(), Doing::finished);
    const json run = p.lesson.scores().at("run");
    CHECK_EQ(run["score"], score);
    CHECK_EQ(run["best_score"], score);
    CHECK_EQ(run["last_score"], score);
    CHECK_EQ(run["right"], 40);
    CHECK_EQ(run["best_wpm"], best);
    CHECK_EQ(p.look("wpm"), 20);  // the game's speed for the next run is the one you chose
    p.wait(10'000);
    CHECK_EQ(p.lesson.doing(), Doing::finished);
    p.lesson.start(p.now);
    p.wait_for(Doing::your_turn);
    CHECK_EQ(p.lesson.scores().at("run").at("number"), 1);
    CHECK_EQ(p.lesson.scores().at("run").at("score"), 0);
    CHECK_EQ(refused([&] { p.lesson.set_level(3); }), "This lesson has no levels.");
    p.lesson.stop();
    p.lesson.clear_scores(Kind::callsigns);
    CHECK_EQ(p.lesson.scores().at("run").at("best_score"), 0);
}

void made_up_ones() {
    const Random random = dice();
    int moving = 0;
    for (int i = 0; i < 2000; ++i) {
        const std::string c = made_up_call(random);
        CHECK(c.size() >= 4 && c.size() <= 11);
        CHECK(c.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/") == c.npos);
        moving += c.find('/') != c.npos;
    }
    CHECK(moving > 200 && moving < 600);
}

// ---- Send freely

void free_sending() {
    Pupil p(Kind::free);
    CHECK(p.lesson.wants_the_key());
    CHECK_EQ(refused([&] { p.lesson.start(0); }), "Just key. There is nothing to start.");
    p.key(" THE  QUICK");
    p.lesson.keyed("<?>", p.now);
    CHECK_EQ(p.look("text"), "THE QUICK<?>");
    for (int i = 0; i < 200; ++i) p.key(" FOX" + std::to_string(i));
    const auto text = p.look("text").get<std::string>();
    CHECK(text.size() <= 400 && text.size() > 390);
    CHECK(text.starts_with("FOX"));
    for (int i = 0; i < 1000; ++i) p.key("E");  // one word without an end
    CHECK(p.look("text").get<std::string>().size() <= 400);
    p.lesson.clear_text();
    CHECK_EQ(p.look("text"), "");
}

// ---- What is kept

void kept() {
    Pupil p(Kind::letters);
    p.lesson.set_wpm(22);
    p.lesson.set_at_a_time(2);
    p.lesson.start(p.now);
    for (int i = 0; i < 12; ++i) p.wait_for(Doing::your_turn), p.key(p.sounds);
    p.lesson.choose(Kind::callsigns);
    const json keep = p.lesson.to_keep();

    Pupil again(Kind::letters);
    again.lesson.from_kept(json::parse(keep.dump()));
    CHECK_EQ(again.lesson.to_keep(), keep);
    CHECK_EQ(std::string(name_of(again.lesson.kind())), "callsigns");
    again.lesson.choose(Kind::letters);
    CHECK_EQ(again.look("level"), 3);
    CHECK_EQ(again.look("wpm"), 22);
    again.lesson.clear_scores(Kind::letters);
    CHECK_EQ(again.look("level"), 3);  // it stays
    const json cleared = again.lesson.scores();
    for (const json& c : cleared.at("letters").at("characters")) CHECK_EQ(c.at("tries"), 0);

    // The next day.
    CHECK_EQ(p.lesson.scores().at("today").at("tries"), 12);
    ++p.today;
    p.wait(10);
    CHECK_EQ(p.lesson.scores().at("today").at("tries"), 0);

    // Broken ones cost only what is broken.
    for (
        const char* odd :
        {"null", "[]", "5", "\"x\"", "{}", R"({"letters":5,"run":[],"today":"x","wpm":"fast"})",
         R"({"wpm":1e30,"letters":{"level":-5,"at_a_time":700,"tries":{"K":"012","M":5,"R":"1111111111111111111111111"}}})",
         R"({"lesson":7,"copying":{"level":12}})"}) {
        Lesson l(dice());
        l.from_kept(json::parse(odd));
        CHECK_EQ(l.look().at("wpm"), 15);
        CHECK_EQ(l.look().at("level"), 2);
        l.start(0);
        l.time_is(5000, 1);
        CHECK(l.take_play().has_value());
    }
}

// Anything in any order, and it goes on.
void whatever_comes() {
    std::mt19937 engine(1);
    const auto pick = [&](int n) { return std::uniform_int_distribution<int>(0, n - 1)(engine); };
    Pupil p(Kind::letters);
    for (int i = 0; i < 50'000; ++i) {
        try {
            switch (pick(14)) {
                case 0:
                    p.lesson.choose(static_cast<Kind>(pick(4)));
                    break;
                case 1:
                case 2:
                    p.lesson.start(p.now);
                    break;
                case 3:
                    if (!pick(5)) p.lesson.stop();
                    break;
                case 4:
                    p.lesson.again(p.now);
                    break;
                case 5:
                    p.lesson.set_level(pick(50));
                    break;
                case 6:
                    p.lesson.set_at_a_time(pick(9));
                    break;
                case 7:
                    p.lesson.set_wpm(pick(80));
                    break;
                case 8:
                    p.lesson.type(std::string(1, static_cast<char>(pick(256))), p.now);
                    break;
                case 9:
                    p.lesson.rub_out();
                    break;
                case 10:
                    p.lesson.done(p.now);
                    break;
                case 11:
                    p.key(pick(3) ? p.sounds : "E ");
                    break;
                default:
                    p.wait(pick(3000));
            }
        } catch (const Refused&) {
        }
        const json l = p.lesson.look();
        if (!CHECK(l.at("answer_ok").empty() || l.at("played").is_string())) return;
        if (l.at("doing") == "stopped" && !CHECK(l.at("played").is_null())) return;
    }
    p.lesson.choose(Kind::letters);
    p.lesson.start(p.now);
    p.wait_for(Doing::your_turn);
}
}  // namespace

int main() {
    letters();
    ends_of_an_answer();
    stop_and_again();
    nine_of_ten();
    what_comes_up();
    copying();
    callsigns();
    made_up_ones();
    free_sending();
    kept();
    whatever_comes();
    return checks_failed();
}
