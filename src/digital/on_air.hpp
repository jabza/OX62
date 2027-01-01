#pragma once
// Puts a sound on the air. Nothing else in this service asks Radio to send (borders_test.sh looks for that).
//
// The radio sends only while this renews it, every quarter of a second, and it does that only while PipeWire
// really takes the sound. When this program freezes, dies or loses its sound, Radio stops 0.9 s after the
// last renewal, whatever else goes wrong.
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "asker.hpp"
#include "common/bus.hpp"
#include "common/sound.hpp"
#include "turn_clock.hpp"

namespace ox::digital {
// One transmission, with all of its sound, so that its length is known before anything is started.
struct Going {
    std::vector<float> sound;  // Wave::samples
    // UTC. When its first sample is due, or 0 for as soon as the radio is ready. What has passed of it by the
    // time the radio is on is left out, as the rest has to stay in step with the turn.
    double at = 0;
    double latest = 0;  // it isn't begun after this, or 0
    int shift_hz = 0;
    double watts = 0;
};

enum class End {
    whole,    // all of it was sent
    late,     // it was too late to begin, so nothing was
    stopped,  // Radio ended it, or never began
};

class OnAir {
public:
    // began is called when the sound begins, and ended once for each send(), unless stop() came first. why is
    // a sentence with End::stopped.
    OnAir(Bus& bus, const Clock& clock, const Asker& asker, std::function<void()> began,
          std::function<void(End, const std::string& why)> ended);
    ~OnAir();
    OnAir(const OnAir&) = delete;
    OnAir& operator=(const OnAir&) = delete;

    // Only when nothing is going out, and only for the asker.
    void send(Going going);
    // The sound fades within 5 ms, and the radio is asked to stop as soon as that is out.
    void stop();
    void radio_says(const json& state);

    bool busy() const { return step_ != Step::nothing; }
    bool on_air() const { return step_ == Step::playing || step_ == Step::ending; }
    bool ours(const json& sending) const;  // Radio's `sending`: whether it's from here
    double ends() const { return ends_; }

private:
    enum class Step { nothing, before, asked, playing, ending };
    using Moment = std::chrono::steady_clock::time_point;
    struct Tape;
    static size_t next(Tape& tape, std::span<float> room, Moment when);

    bool radio_is_quiet() const;
    void ask_in_time();
    void ask();
    void answered(int turn, const Answer& a);
    void play();
    void hold();
    void played();
    void leave();
    void clear();
    void end(End how, const std::string& why = "");
    void gone_from_air();

    Loop& loop_;
    const Clock& clock_;
    const Asker& asker_;
    std::function<void()> began_;
    std::function<void(End, const std::string&)> ended_;
    Client radio_;

    Step step_ = Step::nothing;
    Going going_;
    json state_, stopped_;
    json id_;                      // what Radio calls this one, or null
    json last_id_;                 // and the last one, also when it's over
    int unanswered_ = 0;           // how often Radio was asked to begin and hasn't answered yet
    bool begun_ = false;           // Radio has said that it's sending it
    int turn_ = 0;                 // answers to an earlier one are too late
    double asked_ = 0, ends_ = 0;  // UTC: when send() was called, and when it will be over
    std::shared_ptr<Tape> tape_;
    std::unique_ptr<Player> player_;
    // One that was stopped, until its last sound is out.
    std::unique_ptr<Player> leaving_;
    json leaving_id_;
    Loop::Id holding_ = 0, timer_ = 0, leaving_timer_ = 0;
};
}  // namespace ox::digital
