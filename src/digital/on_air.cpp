#include "on_air.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "common/log.hpp"
#include "reader.hpp"

namespace ox::digital {
namespace {
using namespace std::chrono_literals;
using std::chrono::steady_clock;

constexpr int hold_ms = 900;
constexpr Millis renew(250);
// PipeWire asks for sound every 20 to 40 ms. When it stopped, there is nothing to stay on the air for.
constexpr auto still_limit = 500ms;
constexpr Millis start_limit(3000);
// How long before its first sample Radio is asked: the transmitter needs a moment, and longer when Linux was
// playing something on the speaker.
constexpr double ask_before_s = 0.4;
// The first sound waits this long after the transmitter is on.
constexpr auto settles = 100ms;
constexpr double spare_s = 2;
// How long it waits for the radio to be off the air from the one before.
constexpr double quiet_limit_s = 3;
// Somebody who waited this long for the radio to come on has missed too much of the turn.
constexpr double too_late_s = 1;
// The chip gives the power that is set at this, and distorts above 1.
constexpr float full = 0.8f;
constexpr size_t soft = rate / 200;  // 5 ms
// Until the last soft bit is out of PipeWire and the sound card.
constexpr Millis fades(60);

double seconds(size_t samples) {
    return static_cast<double>(samples) / rate;
}

size_t samples_in(steady_clock::duration d) {
    return static_cast<size_t>(std::max(0.0, std::chrono::duration<double>(d).count()) * rate);
}
}  // namespace

// What PipeWire's thread plays. Only what is atomic is shared with the loop once it runs.
struct OnAir::Tape {
    std::vector<float> sound;
    std::optional<Moment> due;
    Moment not_before;
    bool placed = false;
    size_t quiet = 0, at = 0, came_in = 0, went_out = 0;
    std::atomic<Moment> moved;
    std::atomic<bool> fades = false;
};

size_t OnAir::next(Tape& t, std::span<float> room, Moment when) {
    const Moment now = steady_clock::now();
    t.moved = now;
    if (!std::exchange(t.placed, true)) {
        when = std::clamp(when, now, now + 1s);
        const Moment from = std::max(when, t.not_before);
        const Moment due = t.due.value_or(from);
        t.quiet = samples_in(std::max(from, due) - when);
        t.at = std::min(samples_in(from - due), t.sound.size());
        t.came_in = t.at ? 0 : soft;  // cut in the middle, so it needs a soft beginning
    }
    if (t.fades && t.quiet) return 0;
    size_t n = 0;
    for (; n < room.size() && t.quiet; ++n, --t.quiet) room[n] = 0;
    for (; n < room.size() && t.at < t.sound.size() && t.went_out < soft; ++n) {
        float gain = full;
        if (t.came_in < soft) gain *= static_cast<float>(++t.came_in) / soft;
        if (t.fades) gain *= 1 - static_cast<float>(++t.went_out) / soft;
        room[n] = gain * std::clamp(t.sound[t.at++], -1.0f, 1.0f);
    }
    return n;
}

OnAir::OnAir(Bus& bus, const Clock& clock, const Asker& asker, std::function<void()> began,
             std::function<void(End, const std::string&)> ended)
    : loop_(bus.loop()),
      clock_(clock),
      asker_(asker),
      began_(std::move(began)),
      ended_(std::move(ended)),
      radio_(bus, "Radio") {
    radio_.follow("stopped", [this](const json& s) { stopped_ = s; });
}

// The service is ending, and Radio stops as soon as it's gone from D-Bus.
OnAir::~OnAir() {
    for (Loop::Id id : {holding_, timer_, leaving_timer_}) loop_.cancel(id);
}

bool OnAir::ours(const json& sending) const {
    const json id = sending.is_object() ? sending.value("id", json()) : json();
    // Radio tells everybody that it sends before it tells us what it calls it. We may have stopped it by
    // then.
    if (unanswered_ && !id.is_null()) return sending.value("why", "") == "digital";
    return !id.is_null() && (id == last_id_ || id == leaving_id_);
}

bool OnAir::radio_is_quiet() const {
    return state_.is_object() && state_.value("sending", json()).is_null() && !state_.value("on_air", false);
}

// ---- Beginning

void OnAir::send(Going going) {
    if (busy()) throw std::logic_error("two transmissions at once");
    if (!asker_.anybody()) throw std::logic_error("a transmission that nobody asked for");
    going_ = std::move(going);
    asked_ = clock_.now();
    ends_ = std::max(clock_.now(), going_.at) + seconds(going_.sound.size());
    step_ = Step::before;
    ask_in_time();
}

// Waits for its moment, and for one that was just stopped to be off the air.
void OnAir::ask_in_time() {
    loop_.cancel(std::exchange(timer_, 0));
    if (step_ != Step::before) return;
    const double now = clock_.now();
    if (going_.latest && now > going_.latest) return end(End::late);
    // Asked again soon, as somebody may set the clock meanwhile.
    const double left = std::clamp(going_.at - ask_before_s - now, 0.0, 0.25);
    if (!left && radio_is_quiet() && !leaving_) return ask();
    if (now > std::max(asked_, going_.at) + quiet_limit_s)
        return end(End::stopped, "The radio is still sending something else.");
    timer_ = loop_.after(Millis(left ? static_cast<int>(std::ceil(left * 1000)) : 20), [this] {
        timer_ = 0;
        ask_in_time();
    });
}

void OnAir::ask() {
    step_ = Step::asked;
    id_ = nullptr;
    begun_ = false;
    ++unanswered_;
    const double most = seconds(going_.sound.size()) + ask_before_s + spare_s;
    radio_.send("start",
                {{"why", "digital"},
                 {"sound", "linux"},
                 {"hold_ms", hold_ms},
                 {"at_most_s", static_cast<int>(std::ceil(most))},
                 {"watts", going_.watts},
                 {"shift_hz", going_.shift_hz},
                 {"user", asker_.user()},
                 {"name", asker_.name()}},
                [this, turn = ++turn_](const Answer& a) { answered(turn, a); });
    timer_ = loop_.after(start_limit, [this] {
        timer_ = 0;
        end(End::stopped, "The radio didn't start sending.");
    });
}

void OnAir::answered(int turn, const Answer& a) {
    const json id = a.ok && a.value.is_object() ? a.value.value("id", json()) : json();
    --unanswered_;
    if (!id.is_null()) last_id_ = id;
    if (turn != turn_ || step_ != Step::asked) {
        // Stopped in the meantime, so Radio has to stop too.
        if (!id.is_null()) radio_.send("stop", {{"id", id}});
        return;
    }
    if (id.is_null()) return end(End::stopped, a.ok ? "The radio didn't start sending." : a.error);
    id_ = id;
    holding_ = loop_.every(renew, [this] { hold(); });
    radio_says(state_);
}

void OnAir::radio_says(const json& state) {
    state_ = state;
    // Another Radio counts from 1 again, so what it calls somebody's talk may be what the last one called
    // ours.
    if (!state.is_object()) last_id_ = leaving_id_ = nullptr;
    const json sending = state.is_object() ? state.value("sending", json()) : json();
    const bool mine = !id_.is_null() && sending.is_object() && sending.value("id", json()) == id_;
    switch (step_) {
        case Step::nothing:
        case Step::before:
            return;
        case Step::asked:
            if (mine) begun_ = true;
            if (mine && state.value("on_air", false)) return play();
            if (!mine && (begun_ || !state.is_object())) gone_from_air();
            return;
        case Step::playing:
            if (!mine) gone_from_air();
            return;
        case Step::ending:
            if (!mine && (radio_is_quiet() || !state.is_object())) end(End::whole);
            return;
    }
}

void OnAir::play() {
    if (going_.latest && clock_.now() > going_.latest + too_late_s) return end(End::late);
    step_ = Step::playing;
    loop_.cancel(std::exchange(timer_, 0));
    tape_ = std::make_shared<Tape>();
    tape_->sound = std::move(going_.sound);
    tape_->not_before = steady_clock::now() + settles;
    tape_->moved = steady_clock::now();
    if (going_.at)
        tape_->due = clock_.moment(going_.at);
    else
        ends_ = clock_.now() + 0.1 + seconds(tape_->sound.size());
    const Player::FillFor fill = [tape = tape_](std::span<float> room, Moment when) {
        return next(*tape, room, when);
    };
    // PipeWire can still say so of one that was stopped just before, and then it isn't about this one.
    player_ = std::make_unique<Player>(loop_, "ox62.send", rate, fill, [this, turn = turn_] {
        if (turn == turn_) played();
    });
    began_();
}

// ---- Going on, and ending

void OnAir::hold() {
    if (step_ == Step::playing && steady_clock::now() - tape_->moved.load() > still_limit) {
        return end(End::stopped, "The sound stopped, so the radio did too.");
    }
    radio_.send("hold", {{"id", id_}}, [](const Answer&) {});  // when it's refused, `state` says so too
}

void OnAir::played() {
    player_.reset();
    loop_.cancel(std::exchange(holding_, 0));
    step_ = Step::ending;
    radio_.send("stop", {{"id", id_}});
    timer_ = loop_.after(start_limit, [this] {
        timer_ = 0;
        end(End::whole);
    });
}

void OnAir::stop() {
    if (step_ == Step::playing) {
        tape_->fades = true;
        if (leaving_) leave();
        leaving_ = std::move(player_);
        leaving_id_ = std::exchange(id_, nullptr);
        leaving_timer_ = loop_.after(fades, [this] { leave(); });
    }
    clear();
}

// The last of a sound that was stopped is out.
void OnAir::leave() {
    loop_.cancel(std::exchange(leaving_timer_, 0));
    leaving_.reset();
    if (!leaving_id_.is_null()) radio_.send("stop", {{"id", std::exchange(leaving_id_, nullptr)}});
}

void OnAir::gone_from_air() {
    std::string why = "The radio stopped sending.";
    if (stopped_.is_object() && stopped_.value("id", json()) == id_) why = stopped_.value("why", why);
    end(End::stopped, why);
}

void OnAir::end(End how, const std::string& why) {
    clear();
    ended_(how, why);
}

void OnAir::clear() {
    player_.reset();
    if (!id_.is_null() && step_ != Step::ending) radio_.send("stop", {{"id", id_}});
    id_ = nullptr;
    ++turn_;
    tape_.reset();
    loop_.cancel(std::exchange(holding_, 0));
    loop_.cancel(std::exchange(timer_, 0));
    step_ = Step::nothing;
}
}  // namespace ox::digital
