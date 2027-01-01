#include "sending.hpp"

#include <algorithm>
#include <cmath>

#include "common/clock.hpp"
#include "common/log.hpp"
#include "common/who.hpp"
#include "radio.hpp"

namespace ox {
using namespace std::chrono_literals;

namespace {
constexpr Millis every{100};
constexpr auto speaker_lets_go = 300ms;
constexpr auto chip_starts = 4s;
constexpr auto atu_starts = 3s;
constexpr auto chip_stops = 2s;

int shift_from(const json& args) {
    const double hz = args["shift_hz"].get<double>();
    if (!(std::abs(hz) <= 5000)) throw Refused("That is too far from the dial.");
    return static_cast<int>(std::lround(hz));
}

}  // namespace

Sending::Sending(Service& service, Radio& radio, chip::Link& link, chip::Pins& pins)
    : service_(service), radio_(radio), link_(link), keyer_(service.loop(), link, pins) {
    service.send("start", [this](const json& a, const Caller& c) { return start(a, c); });
    service.send("hold", [this](const json& a, const Caller& c) { return hold(a, c); });
    service.send("stop", [this](const json& a, const Caller& c) { return stop_one(a, c); });
    service.send("morse", [this](const json& a, const Caller& c) { return morse(a, c); });
    service.send("morse_stop", [this](const json&, const Caller& c) { return morse_stop(c); });
    service.send("tune_atu", [this](const json& a, const Caller& c) { return tune_atu(a, c); });
    service.look("atu", [this](const json&, const Caller&) { return atu_; });
    service.look("stopped", [this](const json&, const Caller&) { return stopped_; });
    service.look("morse", [this](const json&, const Caller&) -> json {
        if (!text_) return nullptr;
        return {{"text", text_->text}, {"sent", text_->text.substr(0, text_->sent)}};
    });
    tick_ = service.loop().every(every, [this] { check(); });
}

Sending::~Sending() {
    service_.loop().cancel(tick_);
}

// ---- Beginning

// Who asks, and what for. Refuses whoever may not send at all.
Sending::Lease Sending::ask(const std::string& why, const json& args, const Caller& caller) const {
    Lease l;
    l.why = why;
    l.caller = caller;
    // D-Bus already lets no other program in. This is for the day somebody gets that file wrong.
    static const std::map<std::string, std::string> senders{
        {"ox62-display", "radio"},   {"ox62-web", "web"},     {"ox62-usb", "usb"},
        {"ox62-digital", "digital"}, {"ox62-morse", "morse"}, {"ox62-sound", "sound"},
        {"ox62-antenna", "antenna"}};
    const auto it = senders.find(caller.user);
    if (caller.user.empty() || (it == senders.end() && caller.user.starts_with("ox62")))
        throw Refused("This program isn't allowed to send.");
    not_from_mcp({caller.name, args.value("user", "")});
    l.by = it == senders.end() ? "radio" : it->second;
    // Sound, Morse and the others say for whom they send.
    l.name = args.value("name", "").substr(0, 60);
    // Only somebody on a web page has a name, so one of ours that forgets to say `user` doesn't get around
    // this.
    l.web = l.by == "web" || args.value("user", "") == "ox62-web" ||
            (!l.name.empty() && caller.user.starts_with("ox62-"));
    if (l.web) {
        if (!radio_.web_may_send())
            throw Refused("Sending from the web page is off. It's in Settings, under Web server.");
        if (!radio_.in_control(l.name)) throw Refused("Take control of the radio first.");
    }

    const auto now = Clock::now();
    const auto most = radio::limits(l.web, l.by == "web", args.value("hold_ms", 0),
                                    args.value("at_most_s", 0.0), why == "atu");
    l.hold = most.hold;
    l.hold_until = most.hold ? now + *most.hold : Clock::time_point::max();
    l.end_at = most.most ? now + *most.most : Clock::time_point::max();
    if (args.contains("watts")) l.watts = std::max(0.0, args["watts"].get<double>());
    l.since = std::round(double(utc_us()) / 1e5) / 10;
    return l;
}

json Sending::begin(Lease lease, int shift_hz) {
    if (lease_ || (on_air_ && !letting_go_)) throw Refused("The radio is already sending.");
    if (const auto why = radio_.why_not_send(shift_hz)) throw Refused(*why);
    if (const auto why = wrong_mode(lease)) throw Refused(*why);
    if (const auto why = too_hot(lease)) throw Refused(*why);

    const uint64_t id = lease.id = ++last_id_;
    lease.caller_gone = service_.when_gone(lease.caller, [this, id] {
        if (lease_ && lease_->id == id) stop("The program that was sending has stopped.");
    });
    last_who_ =
        lease.by + (lease.web && lease.by != "web" ? " for the web page" : "") + " (" + lease.why + ")";
    lease_ = std::move(lease);
    shift_hz_ = shift_hz;
    // From here on the chip's settings are those for sending: the frequency, the power and the sound's way
    // in.
    radio_.give_up_speaker();
    lease_->stage_since = Clock::now();
    if (linux_sound() && radio_.speaker_wire_in_use())
        lease_->stage = Stage::waiting_for_speaker;
    else
        key();
    radio_.apply();
    return {{"id", id}};
}

// The only function that presses anything.
void Sending::key() {
    lease_->stage = Stage::keyed;
    lease_->stage_since = Clock::now();
    radio_.apply();  // so that the frequency and the power are on the chip before the press
    if (!lease_) return;
    pressed_ = true;
    if (text_)
        keyer_.morse(text_->steps, [this](size_t step) { morse_step(step); });
    else if (lease_->why == "atu")
        keyer_.tune_atu();
    else if (linux_sound())
        keyer_.linux_sound();
    else
        keyer_.microphone();
}

json Sending::start(const json& args, const Caller& caller) {
    const std::string why = args.at("why").get<std::string>(), sound = args.at("sound").get<std::string>();
    static const std::array kinds{"talk", "message", "digital", "antenna", "usb"};
    if (std::find(kinds.begin(), kinds.end(), why) == kinds.end())
        throw Refused("Nothing sends for " + why + ".");
    if (sound != "mic" && sound != "linux" && sound != "usb")
        throw Refused("The sound is mic, linux or usb.");
    Lease l = ask(why, args, caller);
    l.sound = sound;
    // The radio's own microphone would put the room it's in on the air, without anybody there knowing.
    if (sound == "mic" && (l.web || l.by != "radio"))
        throw Refused("The radio's own microphone is only for whoever is at the radio.");
    if (sound == "usb" && (l.web || (l.by != "radio" && l.by != "usb")))
        throw Refused("The USB cable's sound is only for programs on that computer.");
    if (why == "antenna" && !l.watts) l.watts = 1;
    return begin(std::move(l), args.contains("shift_hz") ? shift_from(args) : 0);
}

json Sending::morse(const json& args, const Caller& caller) {
    Lease l = ask("morse", args, caller);
    const auto text = args.at("text").get<std::string>();
    if (text.size() > 2000) throw Refused("That text is too long.");
    const double wpm = std::clamp(args.value("wpm", radio_.options().get("morse.wpm", 18.0)), 5.0, 50.0);
    const double dash = std::clamp(radio_.options().get("morse.dash", 3.0), 2.5, 4.5);
    Text t{text, morse_steps(text, wpm, dash), 0};
    if (t.steps.empty()) throw Refused("There is nothing in that text that Morse can send.");
    if (lease_) throw Refused("The radio is already sending.");
    text_ = std::move(t);
    try {
        return begin(std::move(l));
    } catch (...) {
        text_.reset();
        throw;
    }
}

json Sending::tune_atu(const json& args, const Caller& caller) {
    // It sends with the chip's own power, whatever we ask for, and that can be too much for the box.
    if (radio_.on_transverter()) throw Refused("The tuner can't be used with a transverter.");
    const json answer = begin(ask("atu", args, caller));
    if (!tuning_atu()) return answer;  // it ended at once
    atu_ = {{"tuning", true}, {"swr", nullptr}, {"result", nullptr}};
    service_.changed("atu", atu_);
    return answer;
}

// ---- Going on

// Whether args says the transmission that goes on now, which only whoever began it may touch.
bool Sending::is_theirs(const json& args, const Caller& caller) const {
    const auto id = args.at("id").get<uint64_t>();
    if (!lease_ || lease_->id != id) return false;
    if (!owned_by(caller)) throw Refused("Somebody else is sending.");
    return true;
}

json Sending::hold(const json& args, const Caller& caller) {
    if (!is_theirs(args, caller)) {
        // A late one never starts anything again.
        if (stopped_.is_object() && stopped_["id"] == args["id"])
            throw Refused(stopped_["why"].get<std::string>());
        throw Refused("That has already ended.");
    }
    if (args.contains("shift_hz")) {
        const int shift_hz = shift_from(args);
        if (const auto why = radio_.why_not_send(shift_hz)) throw Refused(*why);
        shift_hz_ = shift_hz;
        radio_.apply();
    }
    if (lease_ && lease_->hold) lease_->hold_until = Clock::now() + *lease_->hold;
    return nullptr;
}

void Sending::morse_step(size_t step) {
    if (!text_ || !lease_) return;
    if (step > text_->steps.size()) return stop("");
    if (step > 1) text_->sent = text_->steps[step - 2].done;
    service_.changed("morse");
}

void Sending::chip_says(const chip::Link::Status& status) {
    keyer_.chip_says(status);
    check();
}

void Sending::packet(const chip::Packet& p) {
    const auto now = Clock::now();
    on_air_ = p.sending;
    if (!p.sending) went_quiet_ = true;
    if (stuck_ && !p.sending) {
        stuck_ = false;
        radio_.apply();
    }
    // Its flag can still come up just after a press that was very short.
    if (letting_go_ && now - *letting_go_ > (p.sending ? chip_stops : 150ms)) {
        const bool goes_on = p.sending && !went_quiet_;
        // Somebody who took over with the hand microphone looks the same. So only when what we told the chip
        // may have been lost.
        stuck_ = goes_on && link_.last_failure() >= *letting_go_;
        if (stuck_) log_error("The radio chip goes on sending, so its power went to 0");
        letting_go_.reset();
        pressed_ = lease_ && lease_->stage != Stage::waiting_for_speaker;
        // The tuner's carrier has the chip's own power, whatever we say.
        if (goes_on && was_tuning_) radio_.start_the_chip_again();
        radio_.apply();  // the dial goes back to where the person listens
    }
    if (!lease_) return;
    if (lease_->why == "atu") return follow_atu(p, now);
    if (p.sending) {
        lease_->stage = Stage::on_air;
        lease_->quiet_since.reset();
    } else if (lease_->stage == Stage::on_air && !lease_->quiet_since) {
        lease_->quiet_since = now;
    }
}

void Sending::follow_atu(const chip::Packet& p, Clock::time_point now) {
    if (p.sending) {
        lease_->stage = Stage::on_air;
        lease_->quiet_since.reset();
        if (p.swr > 0) atu_["swr"] = p.swr;
        return;
    }
    if (lease_->stage != Stage::on_air) {
        if (now - lease_->stage_since > atu_starts) atu_result("did_not_start");
        return;
    }
    if (p.atu_ready) {
        radio_.atu_found(p.atu_network);
        return atu_result("matched");
    }
    if (!lease_->quiet_since) lease_->quiet_since = now;
    if (now - *lease_->quiet_since > 1s) atu_result("no_match");
}

void Sending::atu_result(const char* result) {
    atu_["result"] = result;
    stop("");
}

// ---- Ending

std::optional<std::string> Sending::wrong_mode(const Lease& l) const {
    if ((l.sound == "linux" || l.sound == "mic") && radio_.in_morse())
        return "The radio is in Morse, which has no sound to send.";
    // In any other mode the chip would open the microphone in the room.
    if (l.sound == "usb" && !radio_.in_digital()) return "Choose a digital mode first.";
    if (l.why == "morse" && !radio_.in_morse()) return "Choose Morse first: CW on top of the radio.";
    return {};
}

// With nobody's finger on a button of the radio it could go on for hours, in an empty room.
std::optional<std::string> Sending::too_hot(const Lease& l) const {
    if (!radio_.too_hot() || (l.why == "talk" && !l.web)) return {};
    return l.web ? "The radio is hot, so nothing is sent from the web page. Let it rest."
                 : "The radio is too hot to send by itself. Let it rest.";
}

std::optional<std::string> Sending::wrong_mode() const {
    return lease_ ? wrong_mode(*lease_) : std::nullopt;
}

// The sentence that says why it can't go on, or nothing.
std::optional<std::string> Sending::must_end(Clock::time_point now) const {
    const Lease& l = *lease_;
    if (now >= l.hold_until) return "The connection dropped, so the radio stopped.";
    if (now >= l.end_at)
        return l.web ? "3 minutes is the limit. Press again."
                     : "The time for this was up, so the radio stopped.";
    if (l.web && !radio_.web_may_send()) return "Sending from the web page was turned off.";
    if (l.web && !radio_.in_control(l.name)) return "Somebody else took control of the radio.";
    if (const auto why = radio_.why_not_send(shift_hz_)) return why;
    if (const auto why = wrong_mode(l)) return why;
    if (const auto why = too_hot(l)) return why;
    if (keyer_.failed()) return "The radio chip didn't do it. Try again.";
    if (l.stage == Stage::keyed && now - l.stage_since > chip_starts)
        return "The radio didn't start sending.";
    // Morse has its rests, and the tuner says by itself when it's done.
    if (!text_ && l.why != "atu" && l.quiet_since && now - *l.quiet_since > 1s)
        return "The radio chip stopped sending by itself.";
    return {};
}

void Sending::judge() {
    if (!lease_) return;
    if (const auto why = must_end(Clock::now())) stop(*why);
}

void Sending::check() {
    judge();
    if (!lease_) return;
    if (lease_->stage == Stage::waiting_for_speaker) {
        if (!radio_.speaker_wire_in_use()) return key();
        if (Clock::now() - lease_->stage_since > speaker_lets_go)
            stop("The speaker was still busy, so nothing was sent. Try again.");
        return;
    }
    keyer_.hold();
}

void Sending::stop_the_page(const std::string& why) {
    if (lease_ && lease_->web) stop(why);
}

void Sending::stop(const std::string& why) {
    if (!lease_) return;
    letting_go_ = Clock::now();
    was_tuning_ = tuning_atu();
    keyer_.let_go();
    const Lease ended = std::move(*lease_);
    lease_.reset();
    went_quiet_ = !on_air_;
    if (text_) {
        text_.reset();
        service_.changed("morse");
    }
    if (ended.why == "atu") {
        atu_["tuning"] = false;
        service_.changed("atu", atu_);
    }
    if (!why.empty()) {
        log_info("Sending by " + last_who_ + " ended early: " + why);
        stopped_ = {{"id", ended.id}, {"name", ended.name}, {"why", why}};
        service_.changed("stopped", stopped_);
    }
    radio_.apply();
}

json Sending::stop_one(const json& args, const Caller& caller) {
    if (is_theirs(args, caller)) stop("");
    return nullptr;
}

json Sending::morse_stop(const Caller& caller) {
    if (text_ && !owned_by(caller)) throw Refused("Somebody else is sending.");
    if (text_) stop("");
    return nullptr;
}

json Sending::state() const {
    if (!lease_) return nullptr;
    json j{{"id", lease_->id},
           {"why", lease_->why},
           {"by", lease_->web ? "web" : lease_->by},
           {"name", nullptr},
           {"since", lease_->since}};
    if (!lease_->name.empty()) j["name"] = lease_->name;
    return j;
}
}  // namespace ox
