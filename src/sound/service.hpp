#pragma once
// The Sound service: recordings, the five messages, beeps, and what plays where.
#include <optional>
#include <string>

#include "common/bus.hpp"
#include "common/settings.hpp"
#include "dictation.hpp"
#include "messages.hpp"
#include "playback.hpp"
#include "recordings.hpp"
#include "sending.hpp"
#include "speaker.hpp"
#include "watch_recorder.hpp"

namespace ox {
class SoundService {
public:
    explicit SoundService(Bus& bus);
    void start() { service_.start(); }

private:
    void open_doors();
    void open_message_doors();
    void open_watch_doors();
    void follow_others();

    json state();
    json back();
    void state_changed();
    void tell(const std::string& sentence);

    std::string record(const json& args, const Caller& caller);
    void play(const json& args);
    void beep();
    void start_up_sound();
    void message_record(const json& args);
    void message_send(const json& args, const Caller& caller);
    Outgoing outgoing(int n, const std::string& his) const;

    Loop& loop_;
    Service service_;
    Settings settings_;
    Client radio_, stations_, system_, display_;
    Messages messages_;
    Recordings recordings_;
    WatchRecorder watch_;
    Speaker speaker_;
    Playback playback_;
    Dictation dictation_;
    Sending sending_;
    json radio_state_ = json::object();
    std::string station_;
    int offset_s_ = 0;  // the radio's own time is this much ahead of UTC
    bool recorded_by_mcp_ = false;
    Loop::Id ticking_ = 0;
    Bus::Watch scanner_;  // it ends with the one who began it
    std::vector<Bus::Watch> watches_;
};
}  // namespace ox
