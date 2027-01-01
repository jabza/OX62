#include "carrier.hpp"

#include <stdexcept>
#include <utility>

namespace ox::antenna {
namespace {
constexpr int hold_ms = 800;
constexpr Millis renew(200);
constexpr Millis often(50);
// For one band: 50 readings of at most 3.5 s. Whatever else goes wrong here, Radio ends it then.
constexpr int longest_s = 180;
// The chip takes another list of bands only some seconds after a transmission.
constexpr Millis ready_limit(8000);
constexpr Millis start_limit(6000), move_limit(2000), quiet_limit(3000), leave_limit(700);

constexpr const char* somebody = "Someone is at the radio.";
}  // namespace

Carrier::Carrier(Bus& bus, Millis pause, std::function<void()> there,
                 std::function<void(const std::string&)> lost, std::function<void()> free)
    : loop_(bus.loop()),
      pause_(pause),
      there_(std::move(there)),
      free_(std::move(free)),
      lost_(std::move(lost)),
      radio_(bus, "Radio") {
    radio_.follow("stopped", [this](const json& s) { stopped_ = s; });
}

// The service is ending, and Radio stops and puts everything back as soon as it's gone from D-Bus.
Carrier::~Carrier() {
    loop_.cancel(tick_);
}

// ---- What Radio says

bool Carrier::is_quiet() const {
    return state_.is_object() && state_.value("sending", json()).is_null() && !state_.value("on_air", false);
}

// Radio tells everybody that it sends before it tells us what it calls it.
bool Carrier::is_ours(const json& sending) const {
    const json id = sending.value("id", json());
    return !id.is_null() &&
           (id == id_ || id == last_id_ || (unanswered_ && sending.value("why", "") == "antenna"));
}

bool Carrier::somebody_else() const {
    const json sending = state_.is_object() ? state_.value("sending", json()) : json();
    return sending.is_object() && !is_ours(sending);
}

void Carrier::radio_says(const json& state) {
    state_ = state;
    if (!is_quiet()) quiet_since_ = Clock::now();
    if (!state.is_object()) {
        id_ = last_id_ = stopped_ = nullptr;  // another Radio counts from 1 again
        has_ = false;
        if (busy() && step_ != Step::leaving) return lose("The radio stopped answering.");
        return look();
    }
    if (step_ == Step::nothing || step_ == Step::borrowing) return;
    if (step_ == Step::leaving) return look();

    const json sending = state.value("sending", json()), borrowed = state.value("borrowed", json());
    const bool why_is_known = !id_.is_null() && stopped_.is_object() && stopped_.value("id", json()) == id_;
    if (!id_.is_null() && sending.is_object() && sending.value("id", json()) == id_)
        begun_ = true;
    else if (begun_ || why_is_known)
        return lose(why_is_known ? stopped_.value("why", "") : "The radio stopped sending.");
    if (somebody_else())
        return lose(sending.value("id", json()).is_null() ? somebody : "The radio is already sending.");
    if (!borrowed.is_object() || borrowed.value("by", "") != "antenna") {
        has_ = false;
        return lose(somebody);
    }
    // Between two bands a person's hand can still turn the dial, also before we have moved it on.
    const bool fm = state.value("mode", "") == "fm";
    const int64_t hz = state.value("hz", int64_t{0});
    const bool here = fm && hz == hz_ && state.value("send_hz", hz_) == hz_;
    const bool still_there = !seen_ && (!from_hz_ || (fm && hz == from_hz_));
    if (!here && !still_there) return lose("Somebody tuned the radio, so the sweep stopped.");
    seen_ = here;
    look();
}

// ---- From one step to the next

void Carrier::to(Step step) {
    step_ = step;
    since_ = Clock::now();
}

void Carrier::begin(const For& whom, int64_t hz) {
    if (busy()) throw std::logic_error("two carriers at once");
    whom_ = whom;
    hz_ = hz;
    from_hz_ = 0;
    tuned_ = seen_ = begun_ = has_ = false;
    to(Step::borrowing);
    tick_ = loop_.every(often, [this] {
        if (!id_.is_null() && Clock::now() - held_ >= renew) hold();
        look();
    });
    borrow();
}

void Carrier::borrow() {
    ++unanswered_;
    // In FM the receiver hisses, so it's silent between two bands. A hand on the radio ends what a page
    // began.
    const json how{{"why", "antenna"}, {"speaker", false}, {"touch", whom_.on_the_page ? "end" : "share"}};
    radio_.listen("borrow", how, [this](const Answer& a) {
        --unanswered_;
        has_ = a.ok;
        if (step_ != Step::borrowing) return look();
        if (!a.ok) return lose(a.error);
        // Before anything is on the air, as its relays only move then.
        radio_.listen("receive", {{"radio.atu", false}}, [this](const Answer& done) {
            if (!done.ok && busy() && step_ != Step::leaving) lose(done.error);
        });
        to(Step::ending_the_last);
        look();
    });
}

void Carrier::go(int64_t hz, bool without_a_break) {
    if (step_ != Step::on_air) throw std::logic_error("it isn't there yet");
    from_hz_ = std::exchange(hz_, hz);
    seen_ = false;
    if (without_a_break) {
        to(Step::moving);
        return tune();
    }
    let_go();
    to(Step::ending_the_last);
    look();
}

// In FM silence is a plain carrier, as strong as it's set to be.
void Carrier::tune() {
    tuned_ = false;
    radio_.listen("tune", {{"hz", hz_}, {"mode", "fm"}}, [this, turn = ++turn_](const Answer& a) {
        if (turn != turn_) return;
        if (!a.ok) return lose(a.error);
        tuned_ = true;
        radio_says(state_);
    });
}

void Carrier::ask() {
    to(Step::asked);
    ++unanswered_;
    const json how{{"why", "antenna"},       {"sound", "linux"},     {"hold_ms", hold_ms},
                   {"at_most_s", longest_s}, {"watts", whom_.watts}, {"user", whom_.user},
                   {"name", whom_.name}};
    radio_.send("start", how, [this](const Answer& a) {
        --unanswered_;
        const json id = a.ok && a.value.is_object() ? a.value.value("id", json()) : json();
        if (!id.is_null()) last_id_ = id;
        if (step_ != Step::asked) {
            // Stopped in the meantime, so Radio has to stop too.
            if (!id.is_null()) radio_.send("stop", {{"id", id}});
            return look();
        }
        if (id.is_null()) return lose(a.ok ? "The radio didn't start sending." : a.error);
        id_ = id;
        held_ = Clock::now();
        radio_says(state_);
    });
}

void Carrier::hold() {
    held_ = Clock::now();
    radio_.send("hold", {{"id", id_}}, [](const Answer&) {});  // when it's refused, `state` says so too
}

// Goes on when what this step waits for is there.
void Carrier::look() {
    const auto now = Clock::now();
    const auto late = [&](Millis limit) { return now - since_ > limit; };
    switch (step_) {
        case Step::nothing:
        case Step::borrowing:
        case Step::on_air:
            return;
        case Step::ending_the_last:
            if (is_quiet()) {
                to(Step::resting);
                return tune();
            }
            if (late(quiet_limit)) lose("The radio is still sending something else.");
            return;
        case Step::resting: {
            const json why = state_.is_object() ? state_.value("can_send", json()) : json();
            if (tuned_ && seen_ && why.is_null() && is_quiet() &&
                now - std::max(since_, quiet_since_) >= pause_)
                return ask();
            if (late(ready_limit))
                lose(why.is_string() ? why.get<std::string>() : "The radio didn't get ready to send.");
            return;
        }
        case Step::asked:
        case Step::moving:
            if (tuned_ && seen_ && begun_ && state_.value("on_air", false)) {
                to(Step::on_air);
                return there_();
            }
            if (late(step_ == Step::asked ? start_limit : move_limit))
                lose(step_ == Step::asked ? "The radio didn't start sending." : "The radio didn't move on.");
            return;
        case Step::leaving:
            if (!unanswered_ && (is_quiet() || somebody_else() || !state_.is_object() || late(leave_limit)))
                give_back();
            return;
    }
}

// ---- Ending

void Carrier::let_go() {
    ++turn_;
    begun_ = seen_ = false;
    if (!id_.is_null()) radio_.send("stop", {{"id", std::exchange(id_, nullptr)}});
}

void Carrier::leave() {
    if (!busy() || step_ == Step::leaving) return;
    let_go();
    to(Step::leaving);
    look();
}

void Carrier::lose(const std::string& why) {
    let_go();
    to(Step::leaving);
    lost_(why);
    look();
}

// Radio takes everything off again that was laid over the person's own settings.
void Carrier::give_back() {
    if (std::exchange(has_, false)) radio_.listen("give_back", json::object(), [](const Answer&) {});
    loop_.cancel(std::exchange(tick_, 0));
    to(Step::nothing);
    free_();
}
}  // namespace ox::antenna
