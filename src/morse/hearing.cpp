#include "hearing.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <utility>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox::morse {
namespace {
using namespace std::chrono_literals;
// Chip's "I'm sending" comes and goes between two words, and the sound of the last letter is still on its
// way.
constexpr auto hand_rests = 1200ms;
constexpr auto box_stays = 20s;  // with nothing more from you
constexpr auto deaf_after = 5s;
constexpr auto sound_follows = 500ms;  // after a turn of the dial
constexpr auto message_pause = 4s;
// Radio can't tell your hand from its own keying, but together they make marks longer than any dash.
constexpr double longer_than_a_dash = 1.5, late_ms = 30;
constexpr size_t enough_measured = 5, most_measured = 600;

bool is_morse(const json& radio) {
    const std::string mode = radio.is_object() ? radio.value("mode", "") : "";
    return mode == "cw" || mode == "cw-r";
}
}  // namespace

float snr_db(const Reading& r) {
    return r.over_db - 21.2f;
}

const char* quality_of(const Reading& r) {
    if (!r.live) return "none";
    return r.over_db < 13 ? "weak" : r.over_db < 20 ? "fair" : "clear";
}

json from_of(const Reading& r) {
    if (!r.from) return nullptr;
    const auto how = r.from->how;
    return {{"call", r.from->call},
            {"certain", r.from->certain},
            {"how", how == Sender::How::cq   ? "cq"
                    : how == Sender::How::de ? "de"
                                             : "alone"},
            {"time", r.lines.at(r.from->line).time}};
}

Hearing::Hearing(Service& service, Settings& settings, Told told)
    : service_(service),
      settings_(settings),
      loop_(service.loop()),
      told_(std::move(told)),
      key_([this](const std::string& letter) { heard_own(letter); }) {
    service_.look("reading", [this](const json&, const Caller&) { return look(); });
    service_.look("text", [this](const json&, const Caller&) { return all_text(); });
    service_.listen("read", [this](const json& a, const Caller& c) -> json {
        ask(a.at("on").get<bool>(), c);
        return nullptr;
    });
    settings_.on("morse.", [this](const std::string& name, const json&) {
        if (name != "morse.tone_hz" && name != "morse.tone_volume" && name != "morse.wpm") return;
        const auto hz = settings_.get("morse.tone_hz", 600.f);
        const int volume = settings_.get("morse.tone_volume", 30);
        for (OwnKey* k : {&key_, &over_ours_}) k->tone(hz, volume);
        if (name == "morse.tone_hz") theirs_hz_.clear();  // the receiver is another now
        if (name == "morse.wpm") key_.expect(settings_.get("morse.wpm", 18.0));
        if (along_) along_->tone(hz);
    });
}

Hearing::~Hearing() {
    loop_.cancel(ticking_);
}

// ---- Who wants it

void Hearing::ask(bool on, const Caller& caller) {
    if (on && no_reader_) throw Refused("Morse can't be read just now.");
    if (on)
        askers_[caller.name] = service_.when_gone(caller, [this, name = caller.name] {
            askers_.erase(name);
            wanted();
        });
    else
        askers_.erase(caller.name);
    wanted();
    if (on && no_reader_) throw Refused("Morse can't be read just now.");
}

void Hearing::chat(bool open) {
    chat_ = open;
    wanted();
}

void Hearing::lesson(bool on, std::function<void(const std::string&)> keyed) {
    key_.drop();
    key_.expect(settings_.get("morse.wpm", 18.0));
    by_hand_.reset();
    lesson_ = on;
    key_wanted_ = false;
    lesson_keyed_ = std::move(keyed);
    wanted();
}

void Hearing::wanted() {
    const bool on = !lesson_ && is_morse(radio_) && (chat_ || !askers_.empty());
    if (on != on_) on ? begin() : end();
    if ((on_ || lesson_) != bool(listener_)) {
        listener_.reset();
        heard_ = Steady::now();
        deaf_ = false;
        loop_.cancel(std::exchange(ticking_, 0));
        if (on_ || lesson_) {
            listener_ = std::make_unique<Listener>(
                "ox62.radio", rate, [this](std::span<const float> s) { hear(s); }, &loop_);
            ticking_ = loop_.every(250ms, [this] { tick(); });
        }
    }
    changed();
}

void Hearing::begin() {
    try {
        along_ = std::make_unique<ReadAlongThread>(deepcw_reader(paths::share("morse-narrow.bin")),
                                                   [this, alive = std::weak_ptr(alive_)] {
                                                       loop_.post([this, alive] {
                                                           if (!alive.expired()) news();
                                                       });
                                                   });
    } catch (const std::exception& e) {
        if (!std::exchange(no_reader_, true)) log_error(std::string("Morse can't be read: ") + e.what());
        return;
    }
    on_ = true;
    lines_before_ = lines_;
    along_->tone(settings_.get("morse.tone_hz", 600.f));
    along_->sending(sending_);
}

void Hearing::end() {
    on_ = false;
    over_ours_.on(false);
    along_.reset();
    reading_ = {};
    pitch_.forget();
    theirs_hz_.clear();
    key_.on(false);
    text_.begin_box();
    told_.read();
}

// ---- The radio

void Hearing::radio_says(const json& state) {
    const json before = std::exchange(radio_, state);
    const bool there = state.is_object(), was_there = before.is_object();
    if (there && was_there) {
        const int64_t from = before.value("hz", int64_t{0}), to = state.value("hz", int64_t{0});
        const bool other = before.value("mode", "") != state.value("mode", "");
        if (from != to || other) moved(from, to, other);
    }
    who_keys(there ? state.value("sending", json()) : json());
    wanted();
}

void Hearing::moved(int64_t from_hz, int64_t to_hz, bool other_mode) {
    moved_ = Steady::now();
    theirs_hz_.clear();
    if (!on_) return;
    along_->moved();
    reading_ = {};
    other_mode ? pitch_.forget() : pitch_.moved(static_cast<float>(to_hz - from_hz));
    text_.begin_box();
    own_time_ = {};
    told_.read();
}

// Nobody else is heard while the radio sends. By hand it's the chip that keys, and then what it lets us hear
// is your own key.
void Hearing::who_keys(const json& sending) {
    const bool by_hand =
        sending.is_object() && sending.value("id", json()).is_null() && sending.value("why", "") == "morse";
    const bool was = std::exchange(sending_, !sending.is_null());
    if (sending_ != was) {
        if (along_) along_->sending(sending_);
        if (sending_) pitch_.forget();
    }
    if (lesson_) return;
    if (by_hand || (was && !sending_ && by_hand_))
        by_hand_ = Steady::now() + hand_rests;
    else if (sending_)
        by_hand_.reset();
    key_.on(on_ && by_hand_.has_value());
    over_ours_.on(on_ && sending_ && !by_hand_);
}

// ---- The sound

void Hearing::hear(std::span<const float> sound) {
    heard_ = Steady::now();
    if (by_hand_ && !sending_ && heard_ > *by_hand_) by_hand_.reset();
    key_.on(lesson_ ? key_wanted_ : on_ && by_hand_.has_value());
    key_.hear(sound);
    if (!on_) return;
    if (sending_) {
        if (!by_hand_) hear_ours(sound);
        return;
    }
    along_->hear(sound);
    if (!pitch_.hear(sound, along_->keyed())) return;
    measure();
    changed();
}

void Hearing::hear_ours(std::span<const float> sound) {
    over_ours_.hear(sound);
    const double dash_ms = settings_.get("morse.dash", 3.0) * 1200 / settings_.get("morse.wpm", 18.0);
    if (over_ours_.down_ms() > longer_than_a_dash * dash_ms + late_ms) told_.touched();
}

void Hearing::measure() {
    if (pitch_.hz() <= 0 || Steady::now() - moved_ < sound_follows) return;
    if (Steady::now() - std::exchange(measured_, Steady::now()) > message_pause) theirs_hz_.clear();
    if (theirs_hz_.size() == most_measured) theirs_hz_.erase(theirs_hz_.begin());
    theirs_hz_.push_back(pitch_.hz());
}

std::optional<int> Hearing::to_their_tone() const {
    if (theirs_hz_.size() < enough_measured) return {};
    std::vector<float> all = theirs_hz_;
    const auto middle = all.begin() + static_cast<std::ptrdiff_t>(all.size() / 2);
    std::nth_element(all.begin(), middle, all.end());
    // The tone rises as the dial goes up, in CW-R too.
    return static_cast<int>(std::lround(settings_.get("morse.tone_hz", 600.f) - *middle));
}

std::optional<int> Hearing::off_hz() const {
    if (!on_ || sending_ || pitch_.hz() <= 0) return {};
    return static_cast<int>(std::lround(pitch_.hz() - settings_.get("morse.tone_hz", 600.f)));
}

void Hearing::heard_own(const std::string& letter) {
    if (lesson_) {
        if (lesson_keyed_) lesson_keyed_(letter);
        return;
    }
    sent(letter);
    own_wpm_ = static_cast<int>(std::lround(key_.wpm()));
    if (told_.keyed) told_.keyed(letter);
}

void Hearing::sent(const std::string& letters) {
    text_.ours(letters, std::time(nullptr));
    own_time_ = Steady::now();
    own_wpm_ = static_cast<int>(settings_.get("morse.wpm", 18.0));
    service_.changed("text");
    changed();
}

bool Hearing::own_lately() const {
    return own_time_ != Steady::time_point{} && Steady::now() - own_time_ < box_stays;
}

// ---- What was read

void Hearing::news() {
    if (!along_) return;
    Reading now = along_->reading();
    if (!now.live && !reading_.live) return;
    for (Line& l : now.lines) lines_ = std::max(lines_, l.number += lines_before_);
    if (!now.lines.empty() && (reading_.lines.empty() || now.lines.back().text != reading_.lines.back().text))
        theirs_time_ = Steady::now();
    reading_ = std::move(now);
    text_.theirs(reading_.lines);
    service_.changed("text");
    told_.read();
    changed();
}

void Hearing::tick() {
    // While something plays on the speaker, or the radio sends, no sound comes from the receiver.
    const std::string speaker = radio_.is_object() ? radio_.value("speaker", "receiver") : "nothing";
    if (!radio_.is_object() || sending_ || speaker == "linux" || speaker == "mic") heard_ = Steady::now();
    deaf_ = Steady::now() - heard_ > deaf_after;
    changed();
}

void Hearing::changed() {
    const bool live = reading_.live || own_lately();
    if (was_live_ && !live) text_.begin_box();
    was_live_ = live;
    if (json now = look(); now != told_look_) {
        service_.changed("reading", now);
        told_look_ = std::move(now);
    }
    told_.changed();
}

json Hearing::look() const {
    const bool own = own_lately(), live = on_ && (reading_.live || own);
    const auto off = off_hz();
    const int wpm = own && (!reading_.live || own_time_ > theirs_time_) ? own_wpm_ : reading_.wpm;
    return {{"on", on_},
            {"live", live},
            {"lines", live ? text_.box() : json::array()},
            {"wpm", live ? wpm : 0},
            {"hz", reading_.live ? json(std::lround(reading_.hz)) : json()},
            {"off_hz", off ? json(*off) : json()},
            {"quality", quality_of(reading_)},
            {"from", from_of(reading_)}};
}
}  // namespace ox::morse
