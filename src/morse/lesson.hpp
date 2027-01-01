#pragma once
// The four lessons, without any sound or radio: what to play next, whose turn it is, whether an answer was
// right, and what comes of it. It only knows what it's told and what time it is, so a test can play an
// evening of them in a moment.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>

#include "scores.hpp"

namespace ox::morse {
constexpr int slowest_wpm = 10, fastest_wpm = 50;

class Lesson {
public:
    enum class Kind { letters, copying, callsigns, free };
    enum class Doing { stopped, playing, your_turn, right, wrong, waiting, finished };
    static constexpr int calls_in_a_run = 50;

    explicit Lesson(Random random) : random_(std::move(random)) {}

    // ---- What the person does. Each throws Refused with a sentence. Times are in ms, of any clock.
    void choose(Kind kind);
    void start(int64_t now);
    void stop();
    void again(int64_t now);
    void set_level(int n);
    void set_at_a_time(int n);
    void set_wpm(int wpm);
    void type(const std::string& character, int64_t now);
    void rub_out();
    void done(int64_t now);  // the answer is, and after a wrong one: go on
    void clear_scores(Kind kind);
    void clear_text() { text_.clear(); }

    // ---- What happens
    void keyed(const std::string& letter, int64_t now);  // " " when a word ends
    void key_wpm(double wpm) { key_wpm_ = wpm; }         // how fast they key
    void key_dash(double dots) { key_dash_ = dots; }
    void time_is(int64_t now, int64_t today);
    // What is to be played from now on, once for each.
    struct Play {
        std::string text;
        int wpm;
    };
    std::optional<Play> take_play() { return std::exchange(play_, {}); }
    void played(int64_t now);  // to its end, and the key is heard again

    // ---- What comes of it
    Kind kind() const { return kind_; }
    Doing doing() const { return doing_; }
    bool running() const { return doing_ != Doing::stopped && doing_ != Doing::finished; }
    bool wants_the_key() const;
    bool nothing_keyed_for(int64_t ms, int64_t now) const;
    json look() const;  // the lesson's part of `practice`
    json scores() const;
    json to_keep() const;
    void from_kept(const json& kept);
    std::optional<std::string> take_news() { return std::exchange(news_, {}); }

private:
    struct Koch {  // Letters or Copying
        Scores scores;
        LastTen ten;
        int level = least_level, at_a_time = 1;
        int right = 0, tried = 0;
    };
    Koch* koch();
    const Koch* koch() const { return const_cast<Lesson*>(this)->koch(); }
    Koch& koch_or_refuse();
    void next(int64_t begins);
    void play_at(int64_t when) { play_at_ = when; }
    void answer(const std::string& letter, int64_t now);
    void check(int64_t now);
    void check_group(Koch& k, int64_t now);
    void check_call(int64_t now);
    bool typing() const {
        return kind_ == Kind::copying && (doing_ == Doing::playing || doing_ == Doing::your_turn);
    }
    int64_t silence_ms() const;
    bool hidden() const;

    Random random_;
    Kind kind_ = Kind::letters;
    Doing doing_ = Doing::stopped;
    Koch letters_, copying_;
    int wpm_ = 15;

    Places played_, answer_;
    Checked checked_;
    bool judged_ = false;  // checked_ is about these
    bool heard_ = false;   // they were played once, or are being played
    bool ended_ = false;   // the person said so, while they still played
    std::optional<Play> play_;
    std::optional<int64_t> play_at_, next_at_;
    bool sounds_ = false;  // a group is being played, or about to
    int64_t began_ = 0, last_key_ = 0;
    double key_wpm_ = 0, key_dash_ = 3;

    struct Run {
        int number = 0, right = 0, score = 0;
        int wpm = 15, next_wpm = 15;
        bool held = false;  // the person has chosen the next one's speed
        int best_score = 0, best_wpm = 0, last_right = 0, last_score = 0;
    } run_;

    struct Today {
        int64_t day = 0;
        int tries = 0, right = 0;
        int64_t ms = 0;
    } today_;
    std::string text_;  // Free sending
    std::optional<std::string> news_;
};

const char* name_of(Lesson::Kind kind);
Lesson::Kind lesson_called(const std::string& name);
const char* name_of(Lesson::Doing doing);
}  // namespace ox::morse
