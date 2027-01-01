#include "practice.hpp"

#include <cmath>
#include <memory>
#include <random>
#include <utility>

#include "common/clock.hpp"
#include "notes.hpp"

namespace ox::morse {
namespace {
using namespace std::chrono_literals;
constexpr int played_at = 48'000;     // as the sound card has it
constexpr auto getting_safe = 3s;     // and then something is wrong
constexpr auto speaker_lets_go = 1s;  // it's ours until Sound has seen that the notes ended
constexpr auto key_is_heard = 250ms;  // after that: the chip has to be told as well
constexpr auto sound_comes = 5s;      // more than the notes take, and there is no sound
constexpr int64_t no_key_ms = 20'000;

int64_t ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
Random dice() {
    return [engine = std::make_shared<std::mt19937>(std::random_device{}())](int n) {
        return std::uniform_int_distribution<int>(0, n - 1)(*engine);
    };
}
}  // namespace

Practice::Practice(Service& service, Settings& settings, Hearing& hearing, Borrow& borrow, Kept& kept,
                   News& news, std::function<void(const std::string&)> lost)
    : service_(service),
      settings_(settings),
      loop_(service.loop()),
      hearing_(hearing),
      borrow_(borrow),
      kept_(kept),
      news_(news),
      lost_(std::move(lost)),
      radio_(service.bus(), "Radio"),
      lesson_(dice()) {
    settings_.on("morse.dash", [this](const std::string&, const json&) {
        lesson_.key_dash(settings_.get("morse.dash", 3.0));
    });
    offer();
}

Practice::~Practice() {
    loop_.cancel(ticking_);
}

void Practice::must_be_open() const {
    if (!open_) throw Refused("Open a lesson first.");
}

void Practice::offer() {
    service_.look("practice", [this](const json&, const Caller&) { return look(); });
    service_.look("scores", [this](const json&, const Caller&) { return lesson_.scores(); });
    const auto add = [this](const char* action, std::function<void(const json&)> what) {
        service_.change(action, [this, what](const json& a, const Caller&) -> json {
            must_be_open();
            what(a);
            after();
            return nullptr;
        });
    };
    add("lesson", [this](const json& a) {
        const auto kind = lesson_called(a.at("name").get<std::string>());
        silence();
        lesson_.choose(kind);
    });
    add("start", [this](const json&) {
        if (!safe()) throw Refused("Wait a moment. The radio is switching its transmitter off.");
        lesson_.start(ms());
    });
    add("stop", [this](const json&) {
        silence();
        lesson_.stop();
    });
    add("again", [this](const json&) {
        lesson_.again(ms());
        silence();
    });
    add("level", [this](const json& a) { lesson_.set_level(a.at("n").get<int>()); });
    add("at_a_time", [this](const json& a) { lesson_.set_at_a_time(a.at("n").get<int>()); });
    add("wpm", [this](const json& a) { lesson_.set_wpm(a.at("wpm").get<int>()); });
    add("your_key", [this](const json& a) {
        const auto which = a.at("which").get<std::string>();
        if (which != "same" && which != "key") throw Refused("Your key has the same speed or its own.");
        same_speed_ = which == "same";
    });
    add("type", [this](const json& a) { lesson_.type(a.at("character").get<std::string>(), ms()); });
    add("rub_out", [this](const json&) { lesson_.rub_out(); });
    add("done", [this](const json&) {
        if (lesson_.doing() == Lesson::Doing::waiting) silence();  // it wants the next one
        lesson_.done(ms());
    });
    add("text_clear", [this](const json&) { lesson_.clear_text(); });
    add("scores_clear",
        [this](const json& a) { lesson_.clear_scores(lesson_called(a.at("lesson").get<std::string>())); });
}

// ---- Opening and closing

void Practice::known() {
    lesson_.from_kept(kept_.get("practice"));
    same_speed_ = kept_.get("your_key") != "key";
    known_ = true;
    after();
}

void Practice::open() {
    open_ = true;
    keyed_ = no_sound_ = false;
    opened_ = Steady::now();
    speed_ = taken_ = expected_ = 0;
    hearing_.lesson(true, [this](const std::string& letter) {
        keyed_ = true;
        lesson_.key_wpm(hearing_.key_wpm());
        lesson_.keyed(letter, ms());
        after();
    });
    borrow_.for_practice(
        {[this] { speed_ = taken_ = 0, after(); }, [this](const std::string& why) { lost_(why); }});
    ticking_ = loop_.every(Millis(50), [this] { tick(); });
    after();
}

void Practice::close(bool alone) {
    if (!open_) return;
    silence();
    lesson_.stop();
    after();
    open_ = false;
    loop_.cancel(std::exchange(ticking_, 0));
    hearing_.lesson(false);
    borrow_.give_back(false, alone);
    after();
}

bool Practice::safe() const {
    const json by = state_.is_object() ? state_.value("borrowed", json()) : json();
    return by.is_object() && by.value("by", "") == "morse" && state_.value("tone_only", false);
}

void Practice::radio_says(const json& state) {
    const bool was = safe();
    state_ = state;
    if (!open_) return;
    if (was && !safe()) {
        silence();
        lesson_.stop();
        opened_ = Steady::now();  // it gets its time again
    }
    after();
}

// ---- The sound

void Practice::tick() {
    lesson_.time_is(ms(), utc_us() / 1'000'000 / 86'400);
    const auto now = Steady::now();
    if (ended_) player_.reset();  // Sound waits for that before it gives the speaker back
    if (ended_ && !free_ && (state_.value("speaker", "") != "linux" || now - *ended_ > speaker_lets_go))
        free_ = now;
    if (free_ && now - *free_ >= key_is_heard) played();
    if (const auto what = lesson_.take_play()) play(*what);
    if (player_ && !ended_ && now > must_end_) {
        silence();
        lesson_.stop();
        no_sound_ = true;
    }
    after();
}

void Practice::play(const Lesson::Play& what) {
    if (!safe()) return;  // it was stopped as well
    std::vector<float> all = notes(what.text, what.wpm, settings_.get("morse.tone_hz", 600.0),
                                   settings_.get("morse.tone_volume", 30), played_at);
    const auto length = std::chrono::milliseconds(all.size() * 1000 / played_at);
    must_end_ = Steady::now() + length + sound_comes;
    ended_.reset();
    free_.reset();
    no_sound_ = false;
    player_ = std::make_unique<Player>(loop_, "ox62.speaker", played_at, Player::all_of(std::move(all)),
                                       [this] { ended_ = Steady::now(); });
}

// The key can be heard again.
void Practice::played() {
    silence();
    lesson_.played(ms());
}

void Practice::silence() {
    player_.reset();
    ended_.reset();
    free_.reset();
}

// A paddle keys as fast as the callsign that was played. Radio forgets that with the lesson.
void Practice::key_speed() {
    const bool game = lesson_.kind() == Lesson::Kind::callsigns && lesson_.running();
    const int want = same_speed_ && game ? lesson_.look().at("wpm").get<int>() : 0;
    if (want == speed_ || !safe()) return;
    speed_ = want;
    radio_.listen("receive", {{"morse.wpm", want ? want : settings_.get("morse.wpm", 18)}},
                  [this, want](const Answer& a) { taken_ = a.ok ? want : 0; });
}

// How fast the key will be, before anything was heard of it: a hand on a straight key does what was played,
// and a paddle what the radio has been told.
void Practice::expect_key() {
    const bool straight = settings_.get("morse.key", std::string("paddle")) == "straight";
    const int wpm = straight ? lesson_.look().at("wpm").get<int>()
                    : taken_ ? taken_
                             : settings_.get("morse.wpm", 18);
    if (wpm != std::exchange(expected_, wpm)) hearing_.expect_key(wpm);
}

// ---- What comes of it

std::optional<std::string> Practice::notice() const {
    if (!open_) return {};
    if (!safe())
        return Steady::now() - opened_ < getting_safe
                   ? std::nullopt
                   : std::optional<std::string>(
                         "This lesson can't start: the radio didn't switch its transmitter off.");
    if (no_sound_ || (hearing_.deaf() && !player_)) return "No sound from the radio.";
    if (lesson_.nothing_keyed_for(no_key_ms, ms())) return "No key heard. Is it plugged into KEY?";
    return {};
}

void Practice::after() {
    hearing_.lesson_wants_key(open_ && safe() && !player_ && lesson_.wants_the_key());
    if (open_) key_speed(), expect_key();
    if (const auto news = lesson_.take_news()) news_.tell(*news, "ok");
    if (known_) {
        kept_.set("practice", lesson_.to_keep());
        kept_.set("your_key", same_speed_ ? "same" : "key");
    }
    if (json now = look(); now != told_) {
        service_.changed("practice", now);
        told_ = std::move(now);
    }
    if (json now = lesson_.scores(); now != told_scores_) {
        service_.changed("scores", now);
        told_scores_ = std::move(now);
    }
}

json Practice::look() const {
    json j = lesson_.look();
    const auto words = notice();
    j.update(
        {{"open", open_},
         {"your_wpm", keyed_ && hearing_.heard_key_wpm() ? json(std::lround(hearing_.key_wpm())) : json()},
         {"your_key", same_speed_ ? "same" : "key"},
         {"notice", words ? json(*words) : json()}});
    return j;
}
}  // namespace ox::morse
