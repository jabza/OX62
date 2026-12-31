#include "sending.hpp"

#include <algorithm>
#include <cmath>

#include "common/log.hpp"

namespace ox {
namespace {
using std::chrono::steady_clock;

// Radio stops sending when it hears nothing from us for this long, so a frozen program can't stay on the air.
constexpr int hold_ms = 1000;
constexpr Millis renew(300);
// Time for the transmitter to come up before the first word.
constexpr double lead_in_s = 0.1;
constexpr Millis start_limit(5000);
// PipeWire may restart in the middle of a message, but the transmitter isn't kept on for silence.
constexpr Millis still_limit(3000);
// How long the web page can have a message repeated. At the radio someone is there to stop it.
constexpr std::chrono::minutes web_limit(3);

json place_of(const json& state) {
    json place;
    for (const char* what : {"hz", "mode", "vfo", "split", "borrowed"})
        place[what] = state.value(what, json());
    return place;
}

bool quiet(const json& state) {
    return state.value("sending", json()).is_null() && !state.value("on_air", false);
}
}  // namespace

Sending::Sending(Service& service, std::function<void()> changed,
                 std::function<void(const std::string&)> tell)
    : service_(service),
      loop_(service.loop()),
      radio_(service.bus(), "Radio"),
      changed_(std::move(changed)),
      tell_(std::move(tell)) {}

void Sending::start(Outgoing message, const Caller& caller, const std::string& user,
                    const std::string& device) {
    if (!radio_state_.is_object()) throw Refused("The radio isn't ready yet.");
    if (const json no = radio_state_.value("can_send", json()); no.is_string())
        throw Refused(no.get<std::string>());
    stop();
    message_ = std::move(message);
    user_ = user;
    device_ = device;
    asker_ = service_.when_gone(caller, [this] { stop(); });
    tuned_ = place_of(radio_state_);
    began_ = steady_clock::now();
    step_ = Step::before;
    // One that was just stopped may take a moment to end.
    timer_ = loop_.after(start_limit, [this] { give_up("The radio is still sending something else."); });
    changed_();
    if (quiet(radio_state_)) ask();
}

void Sending::ask() {
    step_ = Step::asked;
    id_ = nullptr;
    begun_ = false;
    json args{{"name", device_}, {"user", user_}, {"hold_ms", hold_ms}};
    const auto answer = [this, turn = ++turn_](const Answer& a) { answered(turn, a); };
    if (!message_.text.empty()) {
        args["text"] = message_.text;
        radio_.send("morse", args, answer);
    } else {
        args.update({{"why", "message"},
                     {"sound", "linux"},
                     {"at_most_s", static_cast<int>(std::ceil(message_.seconds)) + 5}});
        radio_.send("start", args, answer);
    }
    loop_.cancel(timer_);
    timer_ = loop_.after(start_limit, [this] { give_up("The radio didn't start sending."); });
}

void Sending::answered(int turn, const Answer& a) {
    if (turn != turn_ || step_ != Step::asked) {
        // Stopped in the meantime, so Radio has to stop too.
        if (a.ok && a.value.is_object() && a.value.contains("id"))
            radio_.send("stop", {{"id", a.value["id"]}});
        return;
    }
    if (!a.ok) return give_up(a.error);
    if (!a.value.is_object() || !a.value.contains("id")) return give_up("The radio didn't start sending.");
    id_ = a.value.value("id", json());
    holding_ = loop_.every(renew, [this] { hold(); });
    radio_says(radio_state_);
}

void Sending::radio_says(const json& state) {
    radio_state_ = state;
    const json sending = state.is_object() ? state.value("sending", json()) : json();
    const bool ours = sending.is_object() && !id_.is_null() && sending.value("id", json()) == id_;
    switch (step_) {
        case Step::nothing:
            return;
        case Step::before:
            if (state.is_object() && quiet(state)) ask();
            return;
        case Step::asked:
            if (!ours) return begun_ ? finish() : void();
            begun_ = true;
            // Radio has agreed, but the first word waits until the transmitter is on. Morse is Radio's to
            // key.
            if (message_.text.empty() && !state.value("on_air", false)) return;
            step_ = Step::sending;
            loop_.cancel(std::exchange(timer_, 0));
            until_ = steady_clock::now() + std::chrono::duration_cast<steady_clock::duration>(
                                               std::chrono::duration<double>(message_.seconds));
            if (message_.text.empty()) play();
            return changed_();
        case Step::sending:
            if (ours) break;
            // Radio stopped it, or it's the end of the Morse.
            return message_.text.empty() ? finish() : ask_if_whole();
        case Step::ending:
            if (!ours && message_.text.empty()) return sending.is_null() ? wait() : finish();
            break;
        case Step::waiting:
            break;
    }
    if (may_go_on(state)) return;
    if (step_ == Step::waiting) return finish();
    message_.repeat = false;
}

// Radio keys a text by itself. If it had to stop before the end, `stopped` has the reason.
void Sending::ask_if_whole() {
    step_ = Step::ending;
    radio_.look("stopped", json::object(), [this, turn = turn_](const Answer& a) {
        if (turn != turn_ || step_ != Step::ending) return;
        const bool cut_off = !a.ok || (a.value.is_object() && a.value.value("id", json()) == id_);
        cut_off ? finish() : wait();
    });
}

// Whether it can still repeat: nobody has touched the radio since.
bool Sending::may_go_on(const json& state) const {
    if (!state.is_object() || place_of(state) != tuned_ || !state.value("can_send", json()).is_null())
        return false;
    if (step_ == Step::waiting && !state.value("sending", json()).is_null()) return false;
    return user_ != "ox62-web" || state.value("control", json::object()).value("who", "") == "web";
}

void Sending::play() {
    std::vector<float> samples(static_cast<size_t>(lead_in_s * message_.rate));
    samples.insert(samples.end(), message_.voice.begin(), message_.voice.end());
    moved_ = std::make_shared<std::atomic<steady_clock::time_point>>(steady_clock::now());
    const auto fill = [all = Player::all_of(std::move(samples)), moved = moved_](std::span<float> room) {
        *moved = steady_clock::now();
        return all(room);
    };
    player_ = std::make_unique<Player>(loop_, "ox62.send", message_.rate, fill, [this] { sent(); });
}

void Sending::hold() {
    if (player_ && steady_clock::now() - moved_->load() > still_limit)
        return give_up("The sound stopped, so the message did too.");
    radio_.send("hold", {{"id", id_}});
}

void Sending::sent() {
    player_.reset();
    loop_.cancel(std::exchange(holding_, 0));
    step_ = Step::ending;
    radio_.send("stop", {{"id", id_}});
    timer_ = loop_.after(start_limit, [this] { finish(); });
}

void Sending::wait() {
    loop_.cancel(std::exchange(timer_, 0));
    const auto next = steady_clock::now() + std::chrono::seconds(message_.wait_s);
    if (!message_.repeat || (user_ == "ox62-web" && next - began_ > web_limit)) return finish();
    step_ = Step::waiting;
    until_ = next;
    timer_ = loop_.after(std::chrono::seconds(message_.wait_s), [this] {
        timer_ = 0;
        ask();
        changed_();
    });
    if (!may_go_on(radio_state_)) return finish();
    changed_();
}

void Sending::stop() {
    if (step_ == Step::nothing) return;
    // The sound first, so that nothing half said is still coming.
    player_.reset();
    if (!id_.is_null() && step_ != Step::waiting) radio_.send("stop", {{"id", id_}});
    finish();
}

void Sending::finish() {
    player_.reset();
    loop_.cancel(std::exchange(holding_, 0));
    loop_.cancel(std::exchange(timer_, 0));
    ++turn_;
    id_ = nullptr;
    asker_.reset();
    step_ = Step::nothing;
    changed_();
}

void Sending::give_up(const std::string& sentence) {
    log_info("Message " + std::to_string(message_.n) + " wasn't sent: " + sentence);
    stop();
    tell_(sentence);
}

json Sending::now() const {
    if (step_ == Step::nothing) return nullptr;
    const std::chrono::duration<double> left = until_ - steady_clock::now();
    const bool counting = step_ == Step::sending || step_ == Step::waiting;
    return {{"n", message_.n},
            {"state", step_ == Step::waiting ? "waiting" : "sending"},
            {"left_s", std::round((counting ? std::max(0.0, left.count()) : message_.seconds) * 10) / 10}};
}
}  // namespace ox
