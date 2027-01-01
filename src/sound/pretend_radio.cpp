#include "pretend_radio.hpp"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <ctime>

namespace ox {
PretendRadio::PretendRadio(Bus& bus) : service_(bus, "Radio"), loop_(bus.loop()) {
    state = {{"hz", 14205000},
             {"mode", "usb"},
             {"vfo", "A"},
             {"split", false},
             {"sending", nullptr},
             {"can_send", nullptr},
             {"on_air", false},
             {"borrowed", nullptr},
             {"speaker", "receiver"},
             {"hears_mic", false},
             {"control", {{"who", "radio"}, {"name", ""}}}};
    service_.look("state", [this](const json&, const Caller&) { return state; });
    service_.look("chip", [this](const json&, const Caller&) { return chip; });
    service_.look("stopped", [this](const json&, const Caller&) { return stopped; });
    service_.listen("speaker", [this](const json& args, const Caller&) { return lend(args); });
    service_.send("start", [this](const json& args, const Caller& c) { return start(last_start = args, c); });
    service_.send("hold", [this](const json& args, const Caller&) {
        if (args["id"] == id_ && held_) {
            loop_.cancel(held_);
            held_ = loop_.after(Millis(wanted_["hold_ms"].get<int>()), [this] { stop_sending(); });
        }
        return json();
    });
    service_.send("stop", [this](const json& args, const Caller&) {
        if (args["id"] == id_) stop_sending();
        return json();
    });
    service_.send("morse", [this](const json& args, const Caller& caller) {
        last_morse = args;
        return start(args, caller);
    });
    service_.start();
}

void PretendRadio::set(const json& changes) {
    state.update(changes);
    service_.changed("state", state);
}

json PretendRadio::lend(const json& args) {
    const auto what = args["plays"].get<std::string>();
    if (letting_go_ && what == "receiver") {
        loop_.cancel(std::exchange(letting_go_, 0));
        begin();
        return nullptr;
    }
    if (!refuse_speaker.empty()) throw Refused(refuse_speaker);
    if (letting_go_ || !state["sending"].is_null()) throw Refused("The radio is sending.");
    plays.push_back(what);
    set({{"speaker", what}, {"hears_mic", false}});
    loop_.cancel(std::exchange(switching_, 0));
    // The word takes its time to the chip, and that's when the microphone takes the receiver's place.
    if (what == "mic")
        switching_ = loop_.after(Millis(chip_takes_ms), [this] {
            switching_ = 0;
            if (on_mic) on_mic();
            set({{"hears_mic", true}});
        });
    return nullptr;
}

json PretendRadio::start(const json& args, const Caller& caller) {
    if (!state["can_send"].is_null()) throw Refused(state["can_send"].get<std::string>());
    if (!state["sending"].is_null()) throw Refused("Something else is being sent.");
    wanted_ = args;
    ++id_;
    if (!caller.name.empty()) {
        sender_ = service_.when_gone(caller, [this] { stop_sending(); });
        // Nobody sends for longer than this without saying so again.
        if (!wanted_.contains("hold_ms")) wanted_["hold_ms"] = 1000;
    }
    if (state["speaker"] == "linux" || state["speaker"] == "mic") {
        loop_.cancel(std::exchange(switching_, 0));
        set({{"speaker", "receiver"}, {"hears_mic", false}});
        letting_go_ = loop_.after(Millis(300), [this] { letting_go_ = 0; });
    } else {
        begin();
    }
    return {{"id", id_}};
}

void PretendRadio::begin() {
    if (wanted_.contains("hold_ms"))
        held_ = loop_.after(Millis(wanted_["hold_ms"].get<int>()), [this] { stop_sending(); });
    const json sending{{"id", id_},
                       {"why", wanted_.value("why", "morse")},
                       {"by", wanted_.value("by", "sound")},
                       {"name", wanted_.value("name", "")},
                       {"since", std::time(nullptr)}};
    set({{"sending", sending}});
    // The chip takes its time to go on, more than the lead-in of a message, and to go off.
    loop_.cancel(keying_);
    keying_ = loop_.after(Millis(300), [this] {
        ++starts;
        if (on_start) on_start();
        set({{"on_air", true}});
    });
}

void PretendRadio::stop_sending(const std::string& why) {
    if (state["sending"].is_null()) return;
    loop_.cancel(std::exchange(held_, 0));
    loop_.cancel(std::exchange(keying_, 0));
    if (!why.empty()) stopped = {{"id", id_}, {"why", why}};
    ++stops;
    if (on_stop) on_stop();
    set({{"sending", nullptr}});
    keying_ = loop_.after(Millis(100), [this] { set({{"on_air", false}}); });
}

PretendSettings::PretendSettings(Bus& bus)
    : all_{{"sound.beeps", true},     {"sound.beep_volume", 100},
           {"sound.start_up", false}, {"sound.recordings", 0},
           {"me.call", "N0CALL"},     {"me.ending", "/P"},
           {"me.name", "Sam"},        {"bluetooth.mic", false},
           {"bluetooth.volume", 50},  {"bluetooth.mutes_speaker", true}},
      service_(bus, "Settings") {
    service_.look("settings", [this](const json&, const Caller&) { return all_; });
    service_.start();
}

void PretendSettings::set(const json& values) {
    all_.update(values);
    service_.changed("settings", values);
}

PretendDisplay::PretendDisplay(Bus& bus) : service_(bus, "Display") {
    service_.change("tell", [this](const json& args, const Caller&) {
        told.push_back(args["text"]);
        return json();
    });
    service_.start();
}

SoundProgram::SoundProgram(Bus& bus) : loop_(bus.loop()), client_(bus, "Sound") {
    client_.on_presence([this](bool there) { there_ = there; });
}

SoundProgram::~SoundProgram() {
    kill();
}

void SoundProgram::start() {
    pid_ = fork();
    if (pid_ == 0) {
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        execl(OX62_SOUND, OX62_SOUND, nullptr);
        _exit(1);
    }
    wait_for(loop_, 5000, [&] { return there_; });
    wait_for(loop_, 5000, [&] { return !ask(Door::look, "state").value.is_null(); });
    wait_for(loop_, 300);  // until it knows the settings and what is in PipeWire
}

void SoundProgram::kill() {
    if (!pid_) return;
    ::kill(pid_, SIGKILL);
    waitpid(std::exchange(pid_, 0), nullptr, 0);
}

Answer SoundProgram::ask(Door door, const std::string& what, const json& args) {
    auto answer = std::make_shared<std::optional<Answer>>();
    const auto take = [answer](const Answer& a) { *answer = a; };
    switch (door) {
        case Door::look:
            client_.look(what, args, take);
            break;
        case Door::listen:
            client_.listen(what, args, take);
            break;
        case Door::change:
            client_.change(what, args, take);
            break;
        case Door::send:
            client_.send(what, args, take);
            break;
    }
    wait_for(loop_, 5000, [&] { return answer->has_value(); });
    return answer->value_or(Answer{});
}
}  // namespace ox
