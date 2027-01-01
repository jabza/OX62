#include "receiver.hpp"

#include <cmath>
#include <utility>

#include "common/paths.hpp"
#include "picture.hpp"

namespace ox::scanner {
namespace {
constexpr Millis each_picture(30);  // Radio makes 28 a second
constexpr double drawn_hz = 375;
constexpr const char* volume = "radio.volume";
}  // namespace

Receiver::Receiver(Bus& bus, Settings& settings)
    : loop_(bus.loop()), settings_(settings), radio_(bus, "Radio"), ring_(paths::run("spectrum")) {
    radio_.follow("state", [this](const json& state) { radio_says(state); });
    radio_.follow("meter", [this](const json& m) {
        if (!job_ || !has_ || asked_ || !at_ || !m.is_object()) return;
        const auto dbm = m.find("dbm");
        if (dbm == m.end() || !dbm->is_number() || m.value("hz", int64_t{0}) != at_->hz) return;
        job_->reading(dbm->get<double>());
    });
    radio_.on_presence([this](bool there) {
        if (!there) radio_went();
    });
    // When a person turns the volume, Radio forgets what was laid over it.
    settings_.on(volume, [this](const std::string&, const json&) {
        if (job_ && has_ && quiet_) call("receive", {{volume, 0}});
    });
}

Receiver::~Receiver() {
    loop_.cancel(reading_);
}

void Receiver::call(const std::string& action, const json& args, std::function<void(const Answer&)> fn) {
    radio_.listen(action, args, [this, turn = turn_, fn = std::move(fn)](const Answer& a) {
        if (fn && turn == turn_) fn(a);
    });
}

Spot Receiver::dial() const {
    if (!state_.is_object()) return {};
    return {state_.value("hz", int64_t{0}), state_.value("mode", "")};
}

bool Receiver::sending() const {
    return state_.is_object() &&
           (!state_.value("sending", json()).is_null() || state_.value("on_air", false));
}

bool Receiver::reaches(int64_t hz) const {
    for (const std::string t : {"transverter.1.", "transverter.2."})
        if (settings_.get(t + "on", false) && hz >= settings_.get(t + "from_hz", int64_t{0}) &&
            hz <= settings_.get(t + "to_hz", int64_t{0}))
            return true;
    return (hz >= 100'000 && hz <= 55'000'000) || (hz >= 87'500'000 && hz <= 137'000'000);
}

// ---- Having it

void Receiver::check_free() const {
    if (!state_.is_object()) throw Refused("The radio isn't ready yet.");
    if (sending()) throw Refused("Wait until the radio has finished sending.");
    // MCP makes way, and ours is one that is being given back at this moment.
    const json borrowed = state_.value("borrowed", json());
    const std::string by = borrowed.is_object() ? borrowed.value("by", "") : "";
    if (!by.empty() && by != "mcp" && by != "scanner") throw Refused("Something else is using the radio.");
}

void Receiver::take(Job& job, const Hold& hold) {
    if (job_) give_back(false);
    ++turn_;
    job_ = &job;
    why_ = hold.why;
    has_ = false;
    quiet_ = hold.quiet;
    asked_ = 0;
    at_.reset();
    if (!state_.is_object()) return lose("The radio isn't ready yet.");
    if (!home_) home_ = own_;
    call("borrow",
         {{"why", hold.why},
          {"speaker", !hold.silent},
          {"touch", hold.ends_on_touch ? "end" : "share"},
          {"no_sending", !hold.may_talk}},
         [this, receive = hold.receive](const Answer& a) {
             if (!a.ok) return lose(a.error);
             has_ = true;
             json all = receive;
             if (quiet_) all[volume] = 0;
             if (!all.empty()) this->receive(all);
             job_->has_it();
         });
}

void Receiver::tune(const Spot& to) {
    if (!job_) return;
    at_ = to;
    ++asked_;
    call("tune", {{"hz", to.hz}, {"mode", to.mode}}, [this](const Answer& a) {
        --asked_;
        if (!a.ok && !asked_) job_->cant_tune();
    });
}

void Receiver::send_person_to(const Spot& to) {
    if (!home_) home_ = own_;
    own_ = to;
    radio_.listen("tune", {{"hz", to.hz}, {"mode", to.mode}}, [](const Answer&) {});
}

void Receiver::receive(const json& more) {
    if (job_) call("receive", more);
}

void Receiver::quiet(bool on) {
    if (std::exchange(quiet_, on) == on) return;
    receive({{volume, on ? 0 : settings_.get(volume, 30)}});
}

void Receiver::give_back(bool stays) {
    if (!job_) return;
    pictures(false);
    job_ = nullptr;
    has_ = false;
    ++turn_;
    const auto nothing = [](const Answer&) {};
    if (!state_.is_object()) return;
    // A person's own place can have moved: with the knob, or by listening to something. Then giving it back
    // alone would leave them there.
    const bool moved = home_ && own_ && *home_ != *own_;
    if (!stays && moved) radio_.listen("tune", {{"hz", home_->hz}, {"mode", home_->mode}}, nothing);
    radio_.listen("give_back", {{"stay", stays || moved}}, nothing);
    state_["borrowed"] = nullptr;  // as Radio will say in a moment
    if (stays && at_)
        own_ = at_;
    else if (!stays)
        home_.reset();
}

void Receiver::lose(const std::string& why) {
    Job* job = std::exchange(job_, nullptr);
    if (!job) return;
    pictures(false);
    ++turn_;
    has_ = false;
    job->lost(why);
    // Radio starts where the person was, so that's their place now.
    if (!job_) home_.reset();
}

// ---- What Radio says

void Receiver::radio_went() {
    state_ = nullptr;
    lose("The radio had to start again.");
    if (changed_) changed_();
}

void Receiver::radio_says(const json& state) {
    state_ = state;
    const json by = state.value("borrowed", json());
    const bool ours = by.is_object() && by.value("why", "") == why_;
    if (!by.is_object()) own_ = dial();
    if (job_ && has_ && !ours) {
        lose("Somebody took the radio back.");
    } else if (job_ && has_ && !asked_ && at_ && dial() != *at_) {
        // Nothing of ours is under way, so this was somebody's hand.
        own_ = at_ = dial();
        job_->person_tuned(*at_);
    }
    if (changed_) changed_();
}

// ---- The spectrum

void Receiver::pictures(bool on) {
    if (on == (reading_ != 0)) return;
    if (!on) return loop_.cancel(std::exchange(reading_, 0));
    ring_.skip_to_newest();
    reading_ = loop_.every(each_picture, [this] { read_pictures(); });
}

void Receiver::read_pictures() {
    while (reading_ && job_) {
        auto line = ring_.next();
        if (!line) return;
        if (!has_ || line->sending) continue;
        // Radio shows noise alike at every zoom, as if each point were 375 Hz wide. Here each says what is in
        // it, as the meter would.
        const auto more = static_cast<float>(10 * std::log10(step_of(*line) / drawn_hz));
        for (float& dbm : line->db) dbm += more;
        job_->picture(*line);
    }
}
}  // namespace ox::scanner
