#pragma once
// The WR12: Xiegu's receiver for 54 MHz to 1 GHz, on a USB cable and in the antenna line.
//
// In its bypass the antenna goes straight through it and the radio works as if it weren't there. Out of its
// bypass it hands what it hears to the radio on 5.06 MHz, and sending would go into it and could break it.
// So this file keeps one promise: it is only told what may take it out of its bypass while the radio chip
// can't send, and safe is only true again when it said OK to AT+BYPASS=1 and its relay had time to move.
// AT+BYPASS=0 is one of those words, and so is the whole set-up from AT+INIT on, as nobody knows what that
// does to the relay.
//
// It says OK or ERROR to every command, but not to which. An OK that comes late would look like the answer to
// what was asked after it, so every command that goes unanswered is remembered: see answered().
//
// How it talks, and how long everything takes, is from OpenX6X00's src/wr12.c (Copyright (c) 2026 RF.Guru,
// LGPL 2.1 or later), measured on two real ones.
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "common/loop.hpp"

namespace ox::radio {
constexpr int64_t wr12_if_hz = 5'060'000;  // where the radio hears it
// Whether it takes a WR12 to hear this. FM radio and airband the radio hears by itself.
bool needs_wr12(int64_t hz);

class Wr12 {
public:
    using Clock = std::chrono::steady_clock;

    // Where Linux shows serial ports, where it opens them, and the file that says "it may be out of its
    // bypass" for as long as that may be so, for whoever comes after a crash.
    struct Places {
        std::string tty, dev, mark;
    };
    static Places places();

    struct Status {
        bool there = false;               // something with a WR12's USB id is plugged in
        bool asks = false;                // and nobody has said yet whether it is one
        bool one = false;                 // it is
        bool ready = false;               // it answers, and it's set up
        bool silent = false;              // it doesn't answer, again and again
        bool out = false;                 // the radio has to listen on 5.06 MHz: it is out, or it may be soon
        bool receiving = false;           // it is out of its bypass and hears hz
        int64_t hz = 0;                   // what it last said OK to
        bool refused = false;             // it said ERROR to what it should hear now
        bool lost = false;                // it was unplugged while it may have been out of its bypass
        bool safe = false;                // nothing of it can be between the transmitter and the antenna
        std::string port;                 // like "ttyACM0"
        std::vector<std::string> others;  // ports with the same USB id that aren't a WR12, for a GPS
        bool operator==(const Status&) const = default;
    };

    // chip_is_shut says whether the radio chip has said that it can't send, whoever presses what.
    Wr12(Loop& loop, Places places, std::function<bool()> chip_is_shut, std::function<void()> changed);
    ~Wr12();  // puts it in its bypass
    Wr12(const Wr12&) = delete;
    Wr12& operator=(const Wr12&) = delete;

    // What a person said about each device, by its id. Nothing is said to any device before the first call.
    // was_out: it may have been out of its bypass when the radio was last on.
    void begin(std::map<std::string, bool> answers, bool was_out);
    void answers(std::map<std::string, bool> answers);
    // The device that a person speaks of when they say "this is one" or "it isn't". Empty: there is none.
    std::string id() const;
    // A person at the radio says that there is no WR12 in the antenna line any more.
    void gone_for_good();

    // What to hear, or nothing to be in its bypass.
    void receive(std::optional<int64_t> hz);
    // What chip_is_shut says may have changed. Until it does so nothing is set up and nothing is heard.
    void judge();

    const Status& status() const { return status_; }
    // For Settings to keep: after a power cut with this true nothing may be sent until the WR12 says OK.
    bool may_be_out() const { return out_; }

    // Asks every device that was in use to go into its bypass, without waiting long. For after a crash, when
    // nothing else of ours runs. The file stays, as nobody checks who answered.
    static void put_back(const Places& places);

private:
    struct Device {
        std::string port, id;
    };
    struct Command {
        std::string text;
        uint64_t run;  // the same when it is sent again
        Clock::time_point sent;
    };

    static std::vector<Device> devices(const std::string& tty);

    // Which one is plugged in, and the port.
    void look();
    bool open(const Device& d);
    void close();
    void unplugged();
    void trouble(const std::string& why);

    // What it says.
    void read();
    void answered(bool ok);
    void took(const std::string& command, bool ok);
    void refused(const std::string& command);

    // What we say. next() does whatever is due and sets the timer for what comes after.
    void next();
    std::string wish(Clock::time_point now, Clock::time_point& when);
    bool in_step(const std::string& command) const;
    bool may_leave() const;
    void say(const std::string& command);

    bool mark(bool out);
    void tell();

    Loop& loop_;
    const Places places_;
    const std::function<bool()> chip_is_shut_;
    const std::function<void()> changed_;
    Status status_, told_;
    bool began_ = false;
    std::map<std::string, bool> answers_;

    std::string id_, asked_id_, other_id_;
    int fd_ = -1;
    Loop::Id watch_ = 0, tick_ = 0, timer_ = 0, telling_ = 0;

    // What is known of the relay.
    bool out_ = false;        // it may be out of its bypass: since the last AT+BYPASS=0, or from before us
    bool in_ = false;         // it said OK to AT+BYPASS=1, and heard nothing since that could change it
    bool receiving_ = false;  // it said OK to AT+BYPASS=0
    std::optional<Clock::time_point> relay_moves_until_;

    std::optional<int64_t> wanted_hz_;
    int64_t hz_ = 0, refused_hz_ = 0;
    size_t step_ = 0;  // of the set-up
    bool ready_ = false, lost_ = false, was_shut_ = false;

    std::optional<Command> asked_;    // waits for its answer
    std::deque<Command> unanswered_;  // sent, and no answer seen yet, the oldest first; asked_ is among them
    std::string last_said_;
    uint64_t run_ = 0;
    bool run_is_over_ = true;  // it was answered
    std::string line_;
    std::vector<bool> heard_;  // the answers since the line was last quiet
    size_t bytes_ = 0;         // since the last command
    Clock::time_point last_byte_{}, last_sent_{};

    int missed_ = 0, doubts_ = 0;  // no answer, and ERROR to what it should always do, in a row
    std::string not_yet_;          // it refused this, so not before retry_at_
    Clock::time_point retry_at_{};
    int troubles_ = 0;  // how often we had to begin again
    Millis wait_{};
    Clock::time_point open_at_{}, ready_since_{}, gone_since_{};
};
}  // namespace ox::radio
