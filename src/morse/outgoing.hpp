#pragma once
// Sends one text in Morse. Radio keys it, and has the last word on whether it may. This asks, says several
// times a second that it's still there, and follows how far Radio has come: with what we send, and with what
// another service does, like the messages of MSG.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::morse {
class Outgoing {
public:
    struct Told {
        std::function<void(const std::string& letters)> out;  // these too now, whoever sends them
        std::function<void()> over;
        // Of ours, after over(). Without a why it was stopped by us.
        std::function<void(bool whole, const std::string& why)> ended;
    };
    Outgoing(Bus& bus, Told told);
    ~Outgoing() { loop_.cancel(holding_); }
    Outgoing(const Outgoing&) = delete;
    Outgoing& operator=(const Outgoing&) = delete;

    // user and name say for whom (docs/services.md, Radio).
    void send(const std::string& text, const std::string& user, const std::string& name);
    void stop();
    void radio_says(const json& state);

    bool busy() const { return busy_; }
    const std::string& text() const { return ours_; }
    size_t done() const { return is_ours() ? done_ : 0; }  // letters of it that are out

private:
    bool is_ours() const { return busy_ && !id_.is_null() && keyed_ == id_; }
    void answered(const Answer& a);
    void hold();
    void follow(const json& morse);
    void keyed_ended(bool radio_is_there);
    void finish(bool whole, const std::string& why);

    Loop& loop_;
    Client radio_;
    Told told_;
    json stopped_;  // Radio's last word on what ended early

    // What Radio keys now, ours or not.
    json keyed_;  // its id, or null
    std::string text_;
    size_t done_ = 0;

    bool busy_ = false;
    std::string ours_;
    json id_;       // null until Radio has answered
    int turn_ = 0;  // answers to an earlier one are too late
    Loop::Id holding_ = 0;
};
}  // namespace ox::morse
