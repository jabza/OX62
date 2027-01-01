#include "lesson.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>

#include "common/morse.hpp"

namespace ox::morse {
namespace {
constexpr int64_t hand_off_ms = 1000;  // after a press
constexpr int64_t after_right_ms = 1000, after_wrong_ms = 2500;
constexpr int64_t longest_try_ms = 60'000;  // that counts as practising: somebody went away
constexpr size_t most_text = 400, most_places = 20;
constexpr std::array kinds{"letters", "copying", "callsigns", "free"};
constexpr std::array doings{"stopped", "playing", "your_turn", "right", "wrong", "waiting", "finished"};

json as_bools(const std::vector<bool>& all) {
    json list = json::array();
    for (const bool one : all) list.push_back(one);
    return list;
}
std::string code_of(const Places& places) {
    std::string all;
    for (const std::string& p : places) {
        const MorseSign* sign = morse_at(p);
        all += (all.empty() ? "" : " ") + std::string(sign ? sign->code : "");
    }
    return all;
}
int number(const json& from, const char* name, int otherwise, int least, int most) {
    const auto it = from.find(name);
    if (it == from.end() || !it->is_number()) return otherwise;
    const double n = it->get<double>();
    return n >= least && n <= most ? static_cast<int>(n) : otherwise;
}
constexpr int a_lot = 1'000'000'000;
}  // namespace

const char* name_of(Lesson::Kind kind) {
    return kinds[static_cast<size_t>(kind)];
}
const char* name_of(Lesson::Doing doing) {
    return doings[static_cast<size_t>(doing)];
}
Lesson::Kind lesson_called(const std::string& name) {
    for (size_t i = 0; i < kinds.size(); ++i)
        if (name == kinds[i]) return static_cast<Lesson::Kind>(i);
    throw Refused("There is no lesson with that name.");
}

Lesson::Koch* Lesson::koch() {
    return kind_ == Kind::letters ? &letters_ : kind_ == Kind::copying ? &copying_ : nullptr;
}

Lesson::Koch& Lesson::koch_or_refuse() {
    if (Koch* k = koch()) return *k;
    throw Refused("This lesson has no levels.");
}

// ---- What the person does

void Lesson::choose(Kind kind) {
    stop();
    kind_ = kind;
    letters_.right = letters_.tried = copying_.right = copying_.tried = 0;
}

void Lesson::start(int64_t now) {
    if (kind_ == Kind::free) throw Refused("Just key. There is nothing to start.");
    if (running()) return;
    if (kind_ == Kind::callsigns) {
        run_.number = run_.right = run_.score = 0;
        run_.next_wpm = wpm_;
        run_.held = false;
    }
    next(now + hand_off_ms);
}

void Lesson::stop() {
    doing_ = Doing::stopped;
    played_.clear();
    answer_.clear();
    judged_ = heard_ = ended_ = sounds_ = false;
    play_.reset();
    play_at_.reset();
    next_at_.reset();
}

void Lesson::again(int64_t now) {
    if (played_.empty()) throw Refused("Nothing was played yet.");
    if (!judged_) {
        doing_ = Doing::playing;
        if (kind_ != Kind::copying) answer_.clear();
    }
    next_at_.reset();  // the next one waits for the end of this one
    sounds_ = false;
    play_at(now + hand_off_ms);
}

void Lesson::set_level(int n) {
    Koch& k = koch_or_refuse();
    const int level = std::clamp(n, least_level, most_level);
    if (level == k.level) return;
    k.level = level;
    k.ten.begin_again();
}

void Lesson::set_at_a_time(int n) {
    koch_or_refuse().at_a_time = std::clamp(n, 1, 5);
}

void Lesson::set_wpm(int wpm) {
    wpm = std::clamp(wpm, slowest_wpm, fastest_wpm);
    if (kind_ == Kind::callsigns && running()) {
        run_.next_wpm = wpm;
        run_.held = true;
    } else {
        wpm_ = wpm;
    }
}

void Lesson::type(const std::string& character, int64_t now) {
    if (kind_ != Kind::copying) throw Refused("Answer with your key.");
    if (!typing()) return;
    const char c = character.size() == 1
                       ? static_cast<char>(std::toupper(static_cast<unsigned char>(character[0])))
                       : '\0';
    if (!c || taught.find(c) == taught.npos) throw Refused("The lesson has no such character.");
    if (answer_.size() < played_.size()) answer_.emplace_back(1, c);
    // The last of them can only be a guess while they still play.
    if (doing_ == Doing::your_turn && answer_.size() == played_.size()) check(now);
}

void Lesson::rub_out() {
    if (typing() && !answer_.empty()) answer_.pop_back();
}

void Lesson::done(int64_t now) {
    if (doing_ == Doing::waiting) return next(now + hand_off_ms);
    if (!typing()) return;
    if (doing_ == Doing::your_turn)
        check(now);
    else
        ended_ = true;
}

void Lesson::clear_scores(Kind kind) {
    if (kind == Kind::letters) letters_.scores.clear(), letters_.ten.begin_again();
    if (kind == Kind::copying) copying_.scores.clear(), copying_.ten.begin_again();
    if (kind == Kind::callsigns) run_.best_score = run_.best_wpm = run_.last_right = run_.last_score = 0;
}

// ---- What happens

void Lesson::next(int64_t begins) {
    answer_.clear();
    judged_ = heard_ = ended_ = false;
    next_at_.reset();
    if (const Koch* k = koch()) {
        played_ = places_of(k->scores.pick(k->level, k->at_a_time, random_));
    } else {
        ++run_.number;
        run_.wpm = run_.next_wpm;
        run_.held = false;
        played_ = places_of(made_up_call(random_));
    }
    doing_ = Doing::playing;
    sounds_ = false;  // the end of an older one may still come
    play_at(begins);
}

void Lesson::time_is(int64_t now, int64_t today) {
    if (today != today_.day) today_ = {today, 0, 0, 0};
    if (play_at_ && now >= *play_at_) {
        play_at_.reset();
        sounds_ = true;
        if (!std::exchange(heard_, true)) began_ = now;
        play_ = Play{in_one(played_), kind_ == Kind::callsigns ? run_.wpm : wpm_};
    }
    if (next_at_ && now >= *next_at_) next(now);
    if (doing_ == Doing::your_turn && kind_ != Kind::copying && !answer_.empty() &&
        now - last_key_ > silence_ms())
        check(now);
}

void Lesson::played(int64_t now) {
    if (!std::exchange(sounds_, false)) return;
    if (judged_) {  // they wanted to hear it once more
        if (doing_ == Doing::right || doing_ == Doing::wrong) next_at_ = now + after_right_ms;
        return;
    }
    doing_ = Doing::your_turn;
    last_key_ = now;
    if (ended_ || answer_.size() == played_.size()) check(now);
}

bool Lesson::wants_the_key() const {
    return kind_ == Kind::free || (doing_ == Doing::your_turn && kind_ != Kind::copying);
}

bool Lesson::nothing_keyed_for(int64_t ms, int64_t now) const {
    return doing_ == Doing::your_turn && wants_the_key() && answer_.empty() && now - last_key_ >= ms;
}

void Lesson::keyed(const std::string& letter, int64_t now) {
    if (!wants_the_key()) return;
    if (kind_ == Kind::free) {
        if (letter == " " && (text_.empty() || text_.back() == ' ')) return;
        text_ += letter;
        // Whole words go, and never half a letter.
        while (text_.size() > most_text) text_.erase(0, std::min(text_.find(' '), text_.size() - 1) + 1);
        return;
    }
    last_key_ = now;
    if (letter != " ") return answer(letter, now);
    // In a callsign a pause is only somebody thinking.
    if (kind_ == Kind::letters && !answer_.empty()) check(now);
}

void Lesson::answer(const std::string& letter, int64_t now) {
    if (answer_.size() < most_places) answer_.push_back(letter);
    if (answer_.size() >= played_.size()) check(now);
}

// The longest letter is 0, five dashes and four rests, and it's only known 8.5 dots after its end. So this is
// longer than that at the speed they key at, which can be slower than what was played.
int64_t Lesson::silence_ms() const {
    const int set = kind_ == Kind::callsigns ? run_.wpm : wpm_;
    const double wpm = key_wpm_ > 0 && key_wpm_ < set ? key_wpm_ : set;
    const double dots = 5 * std::max(key_dash_, 3.0) + 15;
    return std::max<int64_t>(3000, std::lround(dots * 1200 / wpm) + 500);
}

void Lesson::check(int64_t now) {
    checked_ = checked(played_, answer_);
    judged_ = true;
    ++today_.tries;
    today_.right += checked_.right;
    today_.ms += std::clamp<int64_t>(now - began_, 0, longest_try_ms);
    if (Koch* k = koch())
        check_group(*k, now);
    else
        check_call(now);
}

void Lesson::check_group(Koch& k, int64_t now) {
    k.scores.group(played_, checked_);
    k.ten.add(checked_.right);
    ++k.tried;
    k.right += checked_.right;
    doing_ = checked_.right ? Doing::right : kind_ == Kind::copying ? Doing::waiting : Doing::wrong;
    if (doing_ != Doing::waiting) next_at_ = now + (checked_.right ? after_right_ms : after_wrong_ms);
    if (!k.ten.next_level() || k.level == most_level) return;
    ++k.level;
    k.ten.begin_again();
    news_ = std::string("New character: ") + taught[static_cast<size_t>(k.level) - 1] + ".";
}

void Lesson::check_call(int64_t now) {
    if (!run_.held)
        run_.next_wpm = std::clamp(run_.wpm + (checked_.right ? 1 : -1), slowest_wpm, fastest_wpm);
    if (checked_.right) {
        ++run_.right;
        run_.score += static_cast<int>(played_.size()) * run_.wpm;
        run_.best_wpm = std::max(run_.best_wpm, run_.wpm);
        run_.best_score = std::max(run_.best_score, run_.score);
    }
    if (run_.number < calls_in_a_run) {
        doing_ = checked_.right ? Doing::right : Doing::wrong;
        next_at_ = now + (checked_.right ? after_right_ms : after_wrong_ms);
        return;
    }
    doing_ = Doing::finished;
    run_.last_right = run_.right;
    run_.last_score = run_.score;
}

// ---- What comes of it

// In Letters you see what was played, to learn it.
bool Lesson::hidden() const {
    return played_.empty() || (!judged_ && (kind_ != Kind::letters || !heard_));
}

json Lesson::look() const {
    const Koch* k = koch();
    const bool calls = kind_ == Kind::callsigns;
    json j{{"lesson", name_of(kind_)},
           {"doing", name_of(doing_)},
           {"wpm", calls && running() ? run_.wpm : wpm_},
           {"next_wpm", calls && running() ? run_.next_wpm : wpm_},
           {"played", hidden() ? json() : json(in_one(played_))},
           {"code", hidden() ? json() : json(code_of(played_))},
           {"places", played_.empty() || calls ? json() : json(played_.size())},
           {"answer", in_one(answer_)},
           {"answer_ok", judged_ ? as_bools(checked_.answer_ok) : json::array()},
           {"played_ok", judged_ ? as_bools(checked_.played_ok) : json::array()},
           {"level", k ? json(k->level) : json()},
           {"at_a_time", k ? json(k->at_a_time) : json()},
           {"next_character", nullptr},
           {"right", calls ? run_.right
                     : k   ? k->right
                           : 0},
           {"tried", calls ? run_.number - (running() && !judged_)
                     : k   ? k->tried
                           : 0},
           {"last_ten", k ? json(k->ten.right()) : json()},
           {"text", text_}};
    if (k && k->level < most_level)
        j["next_character"] = std::string(1, taught[static_cast<size_t>(k->level)]);
    return j;
}

json Lesson::scores() const {
    return {{"letters", {{"characters", letters_.scores.look()}}},
            {"copying", {{"characters", copying_.scores.look()}}},
            {"today",
             {{"tries", today_.tries}, {"right", today_.right}, {"minutes", (today_.ms + 30'000) / 60'000}}},
            {"run",
             {{"number", run_.number},
              {"right", run_.right},
              {"score", run_.score},
              {"best_score", run_.best_score},
              {"best_wpm", run_.best_wpm},
              {"last_right", run_.last_right},
              {"last_score", run_.last_score}}}};
}

json Lesson::to_keep() const {
    const auto koch = [](const Koch& k) {
        return json{{"level", k.level}, {"at_a_time", k.at_a_time}, {"tries", k.scores.to_keep()}};
    };
    return {{"lesson", name_of(kind_)},
            {"wpm", wpm_},
            {"letters", koch(letters_)},
            {"copying", koch(copying_)},
            {"run",
             {{"best_score", run_.best_score},
              {"best_wpm", run_.best_wpm},
              {"last_right", run_.last_right},
              {"last_score", run_.last_score}}},
            {"today",
             {{"day", today_.day}, {"tries", today_.tries}, {"right", today_.right}, {"ms", today_.ms}}}};
}

// Something wrong in it costs only itself.
void Lesson::from_kept(const json& kept) {
    if (!kept.is_object()) return;
    for (size_t i = 0; i < kinds.size(); ++i)
        if (kept.value("lesson", json()) == kinds[i]) kind_ = static_cast<Kind>(i);
    wpm_ = number(kept, "wpm", wpm_, slowest_wpm, fastest_wpm);
    const auto part = [&](const char* name) {
        const json p = kept.value(name, json());
        return p.is_object() ? p : json::object();
    };
    const auto koch = [&](const char* name, Koch& k) {
        const json p = part(name);
        k.level = number(p, "level", k.level, least_level, most_level);
        k.at_a_time = number(p, "at_a_time", k.at_a_time, 1, 5);
        k.scores.from_kept(p.value("tries", json()));
    };
    koch("letters", letters_);
    koch("copying", copying_);
    const json run = part("run"), today = part("today");
    run_.best_score = number(run, "best_score", 0, 0, a_lot);
    run_.best_wpm = number(run, "best_wpm", 0, 0, fastest_wpm);
    run_.last_right = number(run, "last_right", 0, 0, calls_in_a_run);
    run_.last_score = number(run, "last_score", 0, 0, a_lot);
    today_ = {number(today, "day", 0, 0, a_lot), number(today, "tries", 0, 0, a_lot),
              number(today, "right", 0, 0, a_lot), number(today, "ms", 0, 0, a_lot)};
}
}  // namespace ox::morse
