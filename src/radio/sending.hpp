#pragma once
// Who sends, and for how long. Each transmission belongs to the program that asked for it and ends when that
// program does, when it stops renewing its hold, when its time is up, when a rule no longer allows it, or
// when the chip stops answering. All of it is here, so there is one place to look.
//
// It answers the Send door by itself, and its keyer is private: Radio, which answers the other doors, can
// only stop what is being sent, never start it.
#include <chrono>
#include <optional>
#include <string>

#include "chip/keyer.hpp"
#include "common/bus.hpp"

namespace ox {
class Radio;

class Sending {
public:
    using Clock = std::chrono::steady_clock;

    // Registers the Send door's actions, and `morse`, `atu` and `stopped` on Look.
    Sending(Service& service, Radio& radio, chip::Link& link, chip::Pins& pins);
    ~Sending();

    // News from the chip.
    void chip_says(const chip::Link::Status& status);
    void packet(const chip::Packet& p);

    // Ends it when a rule no longer allows it. Before anything new goes to the chip, so that it never sends
    // for a moment where or how it may not.
    void judge();
    // The same ten times a second, and whatever it waits for.
    void check();
    // Why what is being sent doesn't go with the mode, or nothing.
    std::optional<std::string> wrong_mode() const;
    // Ends what the web page sends.
    void stop_the_page(const std::string& why);
    // Ends whatever is being sent. The sentence says why, for whoever was sending; empty when they asked for
    // it.
    void stop(const std::string& why);

    bool active() const { return lease_.has_value(); }
    bool owned_by(const Caller& caller) const { return lease_ && lease_->caller.name == caller.name; }
    uint64_t id() const { return lease_ ? lease_->id : 0; }  // 0: nothing of ours
    // The chip may transmit because of us: now, or for a moment after we let go.
    bool ours() const { return lease_ || letting_go_; }
    // The same from the press on, not from when somebody asked.
    bool pressed() const { return pressed_; }
    // It still sends what we let go of, although it was told to stop. So it gets no power until it does.
    bool stuck() const { return stuck_; }

    // What the chip needs for it.
    bool linux_sound() const { return lease_ && lease_->sound == "linux"; }
    // How far from the dial it is sent, also in the moment after we let go.
    int shift_hz() const { return ours() ? shift_hz_ : 0; }
    bool tuning_atu() const { return lease_ && lease_->why == "atu"; }
    bool digital() const { return lease_ && lease_->why == "digital"; }
    bool antenna_check() const { return lease_ && lease_->why == "antenna"; }
    std::optional<double> watts() const { return lease_ ? lease_->watts : std::nullopt; }

    json state() const;  // for Radio's `sending`: null when we don't send
    // The number of what is on the air, also in the moment after we let go, and who that is, for the log. 0
    // is the chip's own: nobody asked us.
    uint64_t on_air_id() const { return lease_ ? lease_->id : letting_go_ ? last_id_ : 0; }
    std::string log_words() const { return on_air_id() ? last_who_ : "the hand microphone, VOX or the key"; }

private:
    enum class Stage { waiting_for_speaker, keyed, on_air };
    struct Lease {
        uint64_t id = 0;
        std::string why, by, name;
        Caller caller;
        bool web = false;   // for somebody on the web page, whichever program asked
        std::string sound;  // "mic", "linux" or "usb"; empty when the chip makes it
        std::optional<double> watts;
        std::optional<Millis> hold;
        Clock::time_point hold_until, end_at;
        Stage stage = Stage::keyed;
        Clock::time_point stage_since;
        std::optional<Clock::time_point> quiet_since;  // the chip stopped by itself
        double since = 0;
        Bus::Watch caller_gone;
    };
    struct Text {
        std::string text;
        std::vector<MorseStep> steps;
        size_t sent = 0;
    };

    Lease ask(const std::string& why, const json& args, const Caller& caller) const;
    json begin(Lease lease, int shift_hz = 0);
    void key();
    json start(const json& args, const Caller& caller);
    json hold(const json& args, const Caller& caller);
    json stop_one(const json& args, const Caller& caller);
    bool is_theirs(const json& args, const Caller& caller) const;
    json morse(const json& args, const Caller& caller);
    json morse_stop(const Caller& caller);
    json tune_atu(const json& args, const Caller& caller);

    void morse_step(size_t step);
    void follow_atu(const chip::Packet& p, Clock::time_point now);
    void atu_result(const char* result);
    std::optional<std::string> must_end(Clock::time_point now) const;
    std::optional<std::string> wrong_mode(const Lease& lease) const;
    std::optional<std::string> too_hot(const Lease& lease) const;

    Service& service_;
    Radio& radio_;
    const chip::Link& link_;
    chip::Keyer keyer_;

    std::optional<Lease> lease_;
    uint64_t last_id_ = 0;
    std::string last_who_;  // no names: they are people's phones
    int shift_hz_ = 0;
    std::optional<Clock::time_point> letting_go_;  // until the chip says that it receives again
    bool pressed_ = false, was_tuning_ = false;
    bool went_quiet_ = false;  // it did for a moment since we let go
    bool stuck_ = false;
    std::optional<Text> text_;
    json atu_ = {{"tuning", false}, {"swr", nullptr}, {"result", nullptr}};
    json stopped_;
    bool on_air_ = false;
    Loop::Id tick_;
};
}  // namespace ox
