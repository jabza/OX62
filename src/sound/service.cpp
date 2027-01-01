#include "service.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>

#include "common/log.hpp"
#include "common/morse.hpp"
#include "common/paths.hpp"
#include "common/text.hpp"
#include "common/who.hpp"
#include "speech.hpp"
#include "tones.hpp"

namespace ox {
namespace {
// While something runs, its time and level are told this often.
constexpr Millis tick(250);
constexpr int beep_rate = 48000;
// So that you don't miss the start of what made you press Record.
constexpr double before_s = 5;
constexpr double least_s = 3;  // of the last minute, to be worth saving

// The screen and the web page: whoever sits there.
const std::vector<std::string> people = {"ox62-display", "ox62-web"};

int which(const json& args) {
    return args.value("n", 0);
}
}  // namespace

SoundService::SoundService(Bus& bus)
    : loop_(bus.loop()),
      service_(bus, "Sound"),
      settings_(bus),
      radio_(bus, "Radio"),
      stations_(bus, "Stations"),
      system_(bus, "System"),
      display_(bus, "Display"),
      recordings_(
          loop_,
          [this] {
              state_changed();
              service_.changed("recordings");
          },
          [this](const std::string& s) { tell(s); }),
      watch_(recordings_.past()),
      speaker_(bus, [this] { state_changed(); }),
      playback_(speaker_, recordings_.past(), [this] { state_changed(); }),
      dictation_(
          loop_, speaker_, [this] { state_changed(); }, [this](const std::string& s) { tell(s); }),
      sending_(service_, [this] { state_changed(); }, [this](const std::string& s) { tell(s); }) {
    open_doors();
    open_message_doors();
    open_watch_doors();
    follow_others();
}

// ---- What others can ask

void SoundService::open_doors() {
    service_.look("state", [this](const json&, const Caller&) { return state(); });
    service_.look("recordings", [this](const json&, const Caller&) { return recordings_.list(); });
    service_.look("messages", [this](const json&, const Caller&) { return messages_.list(); });

    service_.listen("record",
                    [this](const json& args, const Caller& c) { return json{{"file", record(args, c)}}; });
    service_.listen("record_stop", [this](const json& args, const Caller& c) {
        const std::string file = args.value("file", recordings_.file());
        if (!recordings_.running() || file != recordings_.file()) throw Refused("That isn't being recorded.");
        if (!recorded_by_mcp_) not_from_mcp(c);
        recordings_.stop();
        return json{{"file", file}};
    });
    service_.listen("play", [this](const json& args, const Caller& c) {
        not_from_mcp(c);
        play(args);
        return json();
    });
    service_.listen("play_stop", [this](const json&, const Caller& c) {
        not_from_mcp(c);
        playback_.stop();
        return json();
    });
    service_.listen("beep", [this](const json&, const Caller& c) {
        not_from_mcp(c);
        beep();
        return json();
    });
    service_.change("recording_delete", [this](const json& args, const Caller& c) {
        only_from(people, c);
        recordings_.remove(args.value("file", ""));
        return json();
    });
    service_.change("recording_change", [this](const json& args, const Caller& c) {
        only_from(people, c);
        recordings_.change(args.at("file"), args.at("name"), args.at("note"));
        return json();
    });
    service_.change("recording_add", [this](const json& args, const Caller& c) {
        only_from(people, c);
        const int64_t now = std::time(nullptr);
        const Tuned tuned{args.value("hz", int64_t{0}), plain_text(args.value("mode", ""), "The mode", 10),
                          "", offset_s_};
        recordings_.add(args.at("file"), tuned, std::clamp<int64_t>(args.value("time", now), 0, now),
                        args.value("name", ""), args.value("note", ""));
        return json();
    });
}

void SoundService::open_message_doors() {
    const auto add = [this](Door door, const std::string& action, auto fn) {
        const auto handler = [fn](const json& args, const Caller& caller) {
            fn(args, caller);
            return json();
        };
        door == Door::send ? service_.send(action, handler) : service_.change(action, handler);
    };
    add(Door::change, "message_change", [this](const json& args, const Caller&) {
        messages_.change(which(args), args);
        service_.changed("messages");
    });
    add(Door::change, "message_clear", [this](const json& args, const Caller&) {
        if (sending_.n() == which(args)) throw Refused("It's being sent now.");
        messages_.forget_voice(which(args));
        service_.changed("messages");
    });
    add(Door::change, "message_record", [this](const json& args, const Caller&) { message_record(args); });
    add(Door::change, "message_record_stop",
        [this](const json& args, const Caller&) { dictation_.stop(args.value("keep", true)); });
    add(Door::send, "message_send",
        [this](const json& args, const Caller& caller) { message_send(args, caller); });
    add(Door::send, "message_stop", [this](const json&, const Caller&) { sending_.stop(); });
}

// A watch's recordings belong to Scanner, which also says when.
void SoundService::open_watch_doors() {
    recordings_.on_heard([this](std::span<const int16_t> samples) { watch_.heard(samples); });
    const auto add = [this](const std::string& action, auto fn) {
        service_.listen(action, [fn](const json& args, const Caller& caller) {
            only_from({"ox62-scanner"}, caller);
            fn(args, caller);
            return json();
        });
    };
    add("watch_record", [this](const json& args, const Caller& caller) {
        watch_.start(args.at("watch"), args.at("file"), args.at("seconds"), args.value("before_s", 0.));
        scanner_ = service_.when_gone(caller, [this] { watch_.stop(); });
    });
    add("watch_record_stop", [this](const json&, const Caller&) { watch_.stop(); });
    add("watch_keep", [this](const json& args, const Caller&) {
        const Tuned tuned{args.at("hz"), args.at("mode"), args.value("was", ""), offset_s_};
        recordings_.keep(WatchRecorder::open(args.at("watch"), args.at("file")), tuned, args.at("time"));
    });
}

void SoundService::follow_others() {
    radio_.follow("state", [this](const json& state) {
        const bool tuned = radio_state_.value("hz", json()) != state.value("hz", json()) ||
                           radio_state_.value("mode", json()) != state.value("mode", json());
        if (tuned && playback_.in_past()) playback_.stop();
        radio_state_ = state;
        const bool sending = !state.value("sending", json()).is_null();
        const std::string plays = state.value("speaker", "receiver");
        recordings_.receiver_is_there(!sending && plays != "linux" && plays != "mic");
        if (sending) dictation_.stop_because("Recording stopped, because the radio is sending.");
        dictation_.hears_mic(state.value("hears_mic", false));
        speaker_.radio_says(state);
        sending_.radio_says(state);
    });
    radio_.on_presence([this](bool there) {
        if (there) return;
        radio_state_ = json::object();
        dictation_.stop(false);
        sending_.radio_says(nullptr);
    });
    radio_.follow("chip", [this](const json& chip) {
        if (chip.value("answering", false)) settings_.when_ready([this] { start_up_sound(); });
    });
    stations_.follow("here", [this](const json& here) {
        station_ = here.is_string()   ? here.get<std::string>()
                   : here.is_object() ? here.value("name", "")
                                      : "";
    });
    system_.follow("clock", [this](const json& clock) { offset_s_ = clock.value("offset_s", 0); });
    settings_.on("bluetooth.", [this](const std::string&, const json&) {
        speaker_.use_headset(settings_.get("bluetooth.mutes_speaker", true),
                             settings_.get("bluetooth.mic", false),
                             settings_.get("bluetooth.volume", 50) / 100.0);
    });
}

// ---- What we tell

// How far one can go back, and where nothing was heard, in seconds ago.
json SoundService::back() {
    Past& past = recordings_.past();
    const auto ago = [&](uint64_t moment) {
        return std::round(static_cast<double>(past.now() - moment) / Past::rate * 10) / 10;
    };
    json holes = json::array();
    for (const Past::Hole& h : past.holes()) holes.push_back({ago(h.from), ago(h.to)});
    return {{"has_s", ago(past.ago(Past::keeps_s))}, {"holes", holes}};
}

json SoundService::state() {
    return {{"recording", recordings_.now()},
            {"playing", playback_.now()},
            {"message", dictation_.n() ? dictation_.now() : sending_.now()},
            {"back", back()},
            {"output", speaker_.headset() ? "headset" : "speaker"},
            {"headset_mic", speaker_.headset_mic()}};
}

void SoundService::state_changed() {
    service_.changed("state", state());
    const bool busy = playback_.running() || dictation_.n() || sending_.n();
    if (busy && !ticking_) ticking_ = loop_.every(tick, [this] { service_.changed("state", state()); });
    if (!busy) loop_.cancel(std::exchange(ticking_, 0));
}

void SoundService::tell(const std::string& sentence) {
    display_.change("tell", {{"text", sentence}, {"kind", "warn"}});
}

// ---- Recording and playing

std::string SoundService::record(const json& args, const Caller& caller) {
    if (dictation_.n()) throw Refused("It's recording a message now.");
    if (!radio_state_.contains("hz")) throw Refused("The radio isn't ready yet.");
    const Tuned tuned{radio_state_.value("hz", int64_t{0}), radio_state_.value("mode", ""), station_,
                      offset_s_};
    const Past& past = recordings_.past();
    if (args.contains("last_s")) {
        if (past.now() < least_s * Past::rate) throw Refused("Nothing to save yet.");
        return recordings_.save(tuned, past.ago(std::max(args["last_s"].get<double>(), 1.0)));
    }
    // It would be live again.
    if (playback_.running()) not_from_mcp(caller);
    std::optional<double> seconds;
    uint64_t from = past.now();
    if (args.contains("seconds"))
        seconds = args["seconds"].get<double>();
    else
        from = playback_.in_past() ? playback_.moment() : past.ago(before_s);
    const std::string file = recordings_.start(tuned, from, seconds);
    recorded_by_mcp_ = caller.user == "ox62-mcp";
    // On the speaker the receiver can't be heard while something else plays.
    if (playback_.in_past() || !speaker_.headset()) playback_.stop();
    return file;
}

void SoundService::play(const json& args) {
    if (dictation_.n()) throw Refused("It's recording a message now.");
    if (args.contains("back_s")) return playback_.past(args["back_s"].get<double>());
    if (args.contains("example")) return playback_.example(args["example"].get<std::string>());
    const double from_s = args.value("from_s", 0.0);
    if (args.contains("watch")) return playback_.watch(args["watch"], args.value("file", ""), from_s);
    if (!args.contains("message")) return playback_.file(args.value("file", ""), from_s);
    const int n = args["message"].get<int>();
    auto voice = messages_.voice(n);
    change_level(voice, settings_.get("sound.recordings", 0.0));
    playback_.message(n, std::move(voice), Messages::voice_rate);
}

// The receiver is gone while the speaker plays something else, so a beep never comes between it and a
// decoder.
void SoundService::beep() {
    const bool busy = sending_.n() || dictation_.n() || recordings_.running() || watch_.running() ||
                      playback_.running() || !radio_state_.value("sending", json()).is_null();
    if (busy || !settings_.get("sound.beeps", false)) return;
    if (!speaker_.headset() && speaker_.receiver_in_use()) return;
    const double volume = settings_.get("sound.beep_volume", 50) / 100.0;
    speaker_.play(beep_rate, Player::all_of(press_beep(beep_rate, volume)), [] {});
}

// Once each time the radio is switched on, also when this service has to start again.
void SoundService::start_up_sound() {
    const std::string mark = paths::run("sound-started");
    if (std::filesystem::exists(mark)) return;
    std::ofstream{mark};
    if (!settings_.get("sound.start_up", false) || !radio_state_.value("sending", json()).is_null()) return;
    const double volume = settings_.get("sound.beep_volume", 50) / 100.0;
    try {
        speaker_.play(beep_rate, Player::all_of(ox::start_up_sound(beep_rate, volume)), [] {});
    } catch (const Refused&) {
        // Somebody already talks. Then nobody misses it.
    }
}

// ---- Messages

void SoundService::message_record(const json& args) {
    const int n = which(args);
    messages_.at(n);
    if (recordings_.running()) throw Refused("Stop recording first.");
    if (sending_.n()) throw Refused("Stop the message first.");
    if (!card_has_room()) throw Refused("The card is full. Delete some recordings.");
    playback_.stop();
    dictation_.start(n, Messages::voice_rate, [this, n](std::vector<float> voice) {
        try {
            messages_.keep_voice(n, voice);
        } catch (const Refused& e) {
            tell(e.what());
        }
        service_.changed("messages");
    });
}

void SoundService::message_send(const json& args, const Caller& caller) {
    not_from_mcp({caller.name, args.value("user", "")});
    const int n = which(args);
    if (sending_.n() == n) return sending_.stop();
    if (dictation_.n()) throw Refused("It's recording a message now.");
    Outgoing message = outgoing(n, args.value("his", ""));
    playback_.stop();
    // Display passes on what is pressed on the web page, and stricter rules count for that.
    const std::string user = args.value("user", "") == "ox62-web" ? "ox62-web" : caller.user;
    sending_.start(std::move(message), caller, user, args.value("name", ""));
}

Outgoing SoundService::outgoing(int n, const std::string& his) const {
    const Message& m = messages_.at(n);
    Outgoing out;
    out.n = n;
    out.repeat = m.repeat;
    out.wait_s = m.wait_s;
    const std::string mode = radio_state_.value("mode", "");
    if (mode.ends_with("-d")) throw Refused("Messages work in voice modes and Morse.");
    if (mode == "cw" || mode == "cw-r") {
        const std::string call = settings_.get<std::string>("me.call", "");
        const std::string my = call.empty() ? "" : call + settings_.get<std::string>("me.ending", "");
        out.text = Messages::fill_in(m.text, {my, his, settings_.get<std::string>("me.name", "")});
        // The same steps as Radio will take.
        std::chrono::duration<double> length{0};
        for (const auto& step :
             morse_steps(out.text, settings_.get("morse.wpm", 18.0), settings_.get("morse.dash", 3.0)))
            length += step.down + step.up;
        out.seconds = length.count();
        return out;
    }
    out.voice = messages_.voice(n);
    out.rate = Messages::voice_rate;
    out.seconds = m.seconds;
    change_level(out.voice, settings_.get("sound.recordings", 0.0));
    return out;
}
}  // namespace ox
