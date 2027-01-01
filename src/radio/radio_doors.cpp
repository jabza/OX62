// What Radio answers on Listen and Change. Nothing here can send: Sending has the Send door, and all this
// file can do with it is stop it.
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "common/who.hpp"
#include "radio.hpp"

namespace ox {
using radio::Tuning;

namespace {
int vfo_from(const std::string& name) {
    if (name != "A" && name != "B") throw Refused("There are two VFOs, A and B.");
    return name == "B";
}

Mode mode_by(const std::string& name) {
    const auto m = mode_from(name);
    if (!m) throw Refused("There is no mode called " + name + ".");
    return *m;
}

// What a borrower may lay over the person's settings: how it receives, and nothing about sending.
constexpr std::array receiving{
    "radio.agc",      "radio.agc_hang",   "radio.agc_knee_db",    "radio.agc_slope_db", "radio.att",
    "radio.atu",      "radio.nb",         "radio.nb_strength",    "radio.nb_width",     "radio.notch",
    "radio.notch_hz", "radio.notch_kind", "radio.notch_width_hz", "radio.nr",           "radio.nr_strength",
    "radio.pre",      "radio.rf_gain",    "radio.squelch",        "radio.volume",       "radio.zoom"};

// Settings checks what a person sets, but nobody has looked at this. No setting has a number anywhere near
// the limit; a bigger one could overflow in a sum.
bool could_be(const json& value, const json& persons_own) {
    if (value.is_number())
        return (persons_own.is_number() || persons_own.is_null()) && std::abs(value.get<double>()) <= 10'000;
    return value.type() == persons_own.type() || persons_own.is_null();
}

// How long the page has control without another word, 0.9 s when nobody says.
Millis control_time(const json& args) {
    return Millis(std::clamp(args.value("hold_ms", 900), 100, 3000));
}
}  // namespace

// ---- Who moves the dial

Tuning::Who Radio::mover(const Caller& caller) {
    if (borrow_ && borrow_->caller.name == caller.name) return Tuning::Who::borrower;
    if (lost_.count(caller.name)) throw Refused("Somebody took the radio back.");
    if (caller.user == "ox62-mcp") throw Refused("Borrow the radio first.");
    return Tuning::Who::person;
}

void Radio::move(const Caller& caller, const std::function<void(Tuning::Who)>& fn) {
    const auto who = mover(caller);
    // Nothing may move under what is on the air, but for whoever sends it. The hand microphone is a person's.
    const bool on_air = sending_.active() || chip_keyed_since_;
    if (sending_.active() ? !sending_.owned_by(caller) : on_air && who == Tuning::Who::borrower)
        throw Refused("Wait until the radio has finished sending.");
    if (who == Tuning::Who::person) {
        if (locked_ && caller.user == "ox62-display")
            throw Refused("The buttons and knobs are locked. Hold FST to unlock them.");
        person_acts();
    }
    const Tuning before = tuning_;
    const int64_t before_hz = on_the_dial().hz;
    fn(who);
    if (on_air) {
        const radio::Situation now = on_the_dial();
        auto why = radio::why_not(now);
        if (!why) why = sending_.wrong_mode();
        // A chip that didn't take RX only says that it sends while the button is held, with no power at all.
        if (now.rx_only) why = "Let go of the talk button first.";
        // Other filters come in there, and nothing says that their relays may switch with power on them.
        if (!why && !radio::same_band(before_hz, now.hz)) why = "Wait until the radio has finished sending.";
        if (why) {
            tuning_ = before;
            throw Refused(*why);
        }
        if (on_air_at_) on_air_at_->second = now.chip_hz;
    }
    apply();
}

void Radio::person_acts() {
    if (borrow_ && borrow_->ends_on_touch) end_borrow(false, false);
}

// Somebody is at the radio: with a button, or without one, by the talk button, VOX or the key in KEY.
void Radio::touched(bool button) {
    sending_.stop_the_page("Someone is at the radio.");
    end_control();
    if (button) practice_lock_ = false;
    person_acts();
    apply();
}

// The page in control has to say so again and again. When it's gone, or the web server hangs, it loses
// control by itself, and with it ends what it sends and what another service sends for it.
void Radio::take_control(const json& args, const Caller& caller) {
    const Millis time = control_time(args);
    end_control();
    control_ = args.at("name").get<std::string>().substr(0, 60);
    if (!control_.empty()) {
        control_by_ = caller.name;
        control_gone_ = service_.when_gone(caller, [this] {
            end_control();
            apply();
        });
        control_lasts(time);
    }
    apply();  // which ends what the one before was sending
}

// Not the same as taking it: that, sent just before a hand touched the radio, would take it out of that hand.
void Radio::hold_control(const json& args, const Caller& caller) {
    const Millis time = control_time(args);
    if (control_.empty() || control_by_ != caller.name || args.value("name", control_) != control_)
        throw Refused("The page isn't in control any more.");
    control_lasts(time);
}

void Radio::control_lasts(Millis time) {
    loop().cancel(control_timer_);
    control_timer_ = loop().after(time, [this] {
        control_timer_ = 0;
        sending_.stop_the_page("The connection dropped, so the radio stopped.");
        end_control();
        apply();
    });
}

void Radio::end_control() {
    loop().cancel(std::exchange(control_timer_, 0));
    control_.clear();
    control_by_.clear();
    control_gone_.reset();
}

// ---- Borrowing

void Radio::borrow(const json& args, const Caller& caller) {
    const bool mcp = caller.user == "ox62-mcp";
    const bool again = borrow_ && borrow_->caller.name == caller.name;
    // An app is there because a person opened it, so MCP makes way for it, and for nothing else.
    if (borrow_ && !again && (mcp || borrow_->caller.user != "ox62-mcp"))
        throw Refused("Something else is using the radio.");
    // The dial and the power would change under what somebody says.
    if (chip_keyed_since_ || (sending_.active() && !sending_.owned_by(caller)))
        throw Refused("Wait until the radio has finished sending.");
    Borrow b;
    b.caller = caller;
    b.why = args.value("why", "").substr(0, 60);
    const std::string touch = args.value("touch", mcp ? "end" : "share");
    if (touch != "end" && touch != "share") throw Refused("A touch can only end it or share it.");
    b.ends_on_touch = mcp || touch == "end";
    b.receive_only = mcp || args.value("no_sending", false);
    b.quiet = !args.value("speaker", true);
    std::optional<int> vfo;
    if (args.contains("vfo")) vfo = vfo_from(args["vfo"].get<std::string>());

    if (borrow_) end_borrow(false, again);
    lost_.erase(caller.name);
    b.caller_gone = service_.when_gone(caller, [this, name = caller.name] {
        if (!borrow_ || borrow_->caller.name != name) return;
        practice_lock_ = key_is_a_tone();
        end_borrow(false, false);
        apply();
    });
    borrow_ = std::move(b);
    tuning_.lend(vfo);
    apply();
}

// Practice has the radio, or ended without a person. Should Radio crash now, the next one has to know.
void Radio::mark_practice() {
    if (key_is_a_tone() == practice_marked_) return;
    practice_marked_ = key_is_a_tone();
    std::error_code e;
    if (practice_marked_)
        std::ofstream(paths::run("practice"));
    else
        std::filesystem::remove(paths::run("practice"), e);
}

void Radio::end_borrow(bool stay, bool by_itself) {
    const Borrow ended = std::move(*borrow_);
    if (sending_.owned_by(ended.caller)) sending_.stop(by_itself ? "" : "Someone is at the radio.");
    // Nobody may be sent to another frequency in the middle of what they say.
    if (!stay) sending_.stop("The radio went back to where it was.");
    borrow_.reset();
    if (lost_.size() > 100) lost_.clear();
    if (!by_itself) lost_.insert(ended.caller.name);
    tuning_.give_back(stay);
    options_.over = json::object();
}

void Radio::receive(const json& args, const Caller& caller) {
    if (mover(caller) != Tuning::Who::borrower) throw Refused("Borrow the radio first.");
    for (const auto& [name, value] : args.items()) {
        // How fast the key keys is about sending too, unless it only makes a tone.
        const bool key_speed = name == "morse.wpm" && borrow_->receive_only;
        if (!key_speed && std::find(receiving.begin(), receiving.end(), name) == receiving.end())
            throw Refused("Whoever borrows the radio can only change how it receives.");
        if (!could_be(value, options_.values.value(name, json())))
            throw Refused(name + " can't be set to that.");
    }
    options_.over.update(args);
    apply();
}

// ---- The speaker

void Radio::speaker(const std::string& plays, const Caller& caller) {
    static const std::array kinds{"receiver", "linux", "mic", "nothing"};
    if (std::find(kinds.begin(), kinds.end(), plays) == kinds.end())
        throw Refused(plays.empty() ? "Say what the speaker should play."
                                    : "The speaker can't play " + plays + ".");
    if (plays != "receiver" && (sending_.active() || chip_keyed_since_))
        throw Refused("Wait until the radio has finished sending.");
    speaker_ = plays;
    wire_in_use_ = wire_to_speaker();
    sound_gone_ = service_.when_gone(caller, [this] {
        speaker_ = "receiver";
        wire_in_use_ = false;
        sending_.check();
        apply();
    });
    sending_.check();  // it may be waiting for this
    apply();
}

void Radio::give_up_speaker() {
    if (wire_to_speaker()) speaker_ = "receiver";
}

// ---- The chip's firmware

void Radio::firmware_mode(bool on, const Caller& caller) {
    if (on == updating_) return;
    if (on) {
        if (chip_keyed_since_) throw Refused("Wait until the radio has finished sending.");
        // The chip starts anew after that, with its bands open.
        if (tuning_.on_wr12(tuning_.hz()))
            throw Refused("Tune below 55 MHz first, so that the WR12 lets go of the antenna.");
        if (const char* why = why_not_wr12()) throw Refused(why);
        sending_.stop("The radio's firmware is being updated.");
        updating_ = true;
        link_.stop();
        pins_.close();
        // Another firmware may have another block.
        std::error_code none;
        std::filesystem::remove(calibration_file(), none);
        chip_ = {};
        updater_gone_ = service_.when_gone(caller, [this] {
            // It crashed, perhaps in the middle of writing. The link waits until the chip's line is free. And
            // without its firmware the chip only waits for it, which a reset could end.
            log_warning("System stopped while it had the radio chip");
            updater_died_ = true;
            take_the_chip_back();
        });
        tell("chip", chip_state(), told_chip_);
        apply();
    } else {
        take_the_chip_back();
    }
}

void Radio::take_the_chip_back() {
    updating_ = false;
    updater_gone_.reset();
    pins_.usb_serial(usb_there_);
    link_.start();
    tell("chip", chip_state(), told_chip_);
    apply();
}

// ---- The doors

void Radio::offer_tuning() {
    const auto add = [this](const char* action, std::function<void(const json&, Tuning::Who)> fn) {
        service_.listen(action, [this, fn](const json& a, const Caller& c) -> json {
            move(c, [&](Tuning::Who who) { fn(a, who); });
            return nullptr;
        });
    };
    add("tune", [this](const json& a, Tuning::Who who) {
        std::optional<Mode> mode;
        std::optional<int> vfo;
        if (a.contains("mode")) mode = mode_by(a["mode"].get<std::string>());
        if (a.contains("vfo")) vfo = vfo_from(a["vfo"].get<std::string>());
        const double hz = a.at("hz").get<double>();  // a page can send 7074000.0
        if (!(hz >= 0 && hz <= 2e10)) throw Refused("The radio can't tune there.");
        tuning_.tune(who, static_cast<int64_t>(hz + 0.5), mode, vfo);
    });
    add("nudge", [this](const json& a, Tuning::Who who) {
        tuning_.nudge(who, a.at("clicks").get<int>(), a.value("fast", false), Clock::now());
    });
    add("rit", [this](const json& a, Tuning::Who) { tuning_.rit(a.at("hz").get<int>()); });
    add("mode", [this](const json& a, Tuning::Who who) {
        tuning_.set_mode(who, mode_by(a.at("mode").get<std::string>()));
    });
    add("band", [this](const json& a, Tuning::Who who) {
        if (a.contains("name"))
            tuning_.go_to_band(who, a["name"].get<std::string>());
        else
            tuning_.next_band(who, a.at("by").get<int>());
    });
    add("vfo", [this](const json& a, Tuning::Who who) {
        if (a.value("copy", false)) {
            if (who == Tuning::Who::borrower) throw Refused("Only a person can copy a VFO.");
            return tuning_.copy_vfo();
        }
        const auto use = a.at("use").get<std::string>();
        tuning_.use_vfo(who, use == "other" ? 1 - tuning_.vfo() : vfo_from(use));
    });
}

void Radio::offer_borrowing() {
    service_.listen("borrow", [this](const json& a, const Caller& c) -> json {
        borrow(a, c);
        return nullptr;
    });
    service_.listen("give_back", [this](const json& a, const Caller& c) -> json {
        const bool stay = a.value("stay", false);
        if (lost_.erase(c.name)) return nullptr;  // somebody was quicker
        if (!borrow_ || borrow_->caller.name != c.name) throw Refused("You haven't borrowed the radio.");
        if (a.value("alone", false)) practice_lock_ = key_is_a_tone();
        end_borrow(stay, true);
        apply();
        return nullptr;
    });
    service_.listen("receive", [this](const json& a, const Caller& c) -> json {
        receive(a, c);
        return nullptr;
    });
    service_.listen("take_control", [this](const json& a, const Caller& c) -> json {
        only_from({"ox62-web"}, c);
        take_control(a, c);
        return nullptr;
    });
    service_.listen("hold_control", [this](const json& a, const Caller& c) -> json {
        only_from({"ox62-web"}, c);
        hold_control(a, c);
        return nullptr;
    });
    service_.listen("touched", [this](const json&, const Caller& c) -> json {
        only_from({"ox62-display"}, c);
        touched(true);
        return nullptr;
    });
}

void Radio::offer_the_rest() {
    service_.listen("filter", [this](const json& a, const Caller& c) -> json {
        const auto who = mover(c);
        if (who == Tuning::Who::person) person_acts();
        if (a.contains("preset"))
            tuning_.set_preset(who, a["preset"].get<int>());
        else
            tuning_.set_edges(who, {a.at("low_hz").get<int>(), a.at("high_hz").get<int>()});
        apply();
        return nullptr;
    });
    service_.listen("step", [this](const json& a, const Caller& c) -> json {
        const int by = a.at("by").get<int>();
        if (mover(c) == Tuning::Who::borrower) throw Refused("The tuning step is the person's own.");
        settings_.set({{tuning_.step_name(), tuning_.next_step(by)}});
        return nullptr;
    });
    service_.listen("lock", [this](const json& a, const Caller& c) -> json {
        const bool on = a.at("on").get<bool>();
        not_from_mcp(c);  // it would stay when the radio is given back
        mover(c);
        locked_ = on;
        apply();
        return nullptr;
    });
    service_.listen("mute", [this](const json& a, const Caller& c) -> json {
        const bool on = a.at("on").get<bool>();
        not_from_mcp(c);
        mover(c);
        muted_ = on;
        apply();
        return nullptr;
    });
    service_.listen("speaker", [this](const json& a, const Caller& c) -> json {
        only_from({"ox62-sound"}, c);
        speaker(a.at("plays").get<std::string>(), c);
        return nullptr;
    });
    // Whoever says this has looked at the antenna line, so it has to be somebody at the radio.
    service_.change("wr12", [this](const json& a, const Caller& c) -> json {
        only_from({"ox62-display"}, c);
        if (from_web(a, c)) throw Refused("Answer this at the radio.");
        answer_wr12(a.at("on").get<bool>());
        return nullptr;
    });
    service_.change("firmware_mode", [this](const json& a, const Caller& c) -> json {
        only_from({"root"}, c);
        firmware_mode(a.at("on").get<bool>(), c);
        return nullptr;
    });
}
}  // namespace ox
