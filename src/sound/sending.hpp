#pragma once
// Sends one of the five messages, and sends it again after a wait if it repeats. Everything goes through
// Radio's Send door, which has the last word.
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "common/sound.hpp"

namespace ox {
// What goes out: a text in Morse, or a voice.
struct Outgoing {
    int n = 0;
    std::string text;
    std::vector<float> voice;
    int rate = 0;
    double seconds = 0;
    bool repeat = false;
    int wait_s = 10;
};

class Sending {
public:
    // tell gets a sentence when it couldn't be sent.
    Sending(Service& service, std::function<void()> changed, std::function<void(const std::string&)> tell);

    // Stops whatever it was sending, and sends this. It ends when the program that asked does. user is for
    // whom that was, and device the name of their phone or computer, or empty.
    void start(Outgoing message, const Caller& caller, const std::string& user, const std::string& device);
    void stop();
    void radio_says(const json& state);

    int n() const { return step_ == Step::nothing ? 0 : message_.n; }
    json now() const;  // null, or {n, state, left_s}

private:
    // ending: we told Radio to stop. over: Radio ended it, and we ask why.
    enum class Step { nothing, before, asked, sending, ending, over, waiting };
    void ask();
    void answered(int turn, const Answer& a);
    void play();
    void hold();
    void sent();
    void radio_ended_it();
    void wait();
    void finish();
    void give_up(const std::string& sentence);
    bool from_a_page() const;
    bool still_theirs(const json& state) const;
    bool may_go_on(const json& state) const;

    Service& service_;
    Loop& loop_;
    Client radio_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> tell_;

    Step step_ = Step::nothing;
    Outgoing message_;
    std::string user_, device_;
    Bus::Watch asker_;
    json radio_state_;
    json tuned_;          // where the radio was when it began
    json id_;             // what Radio calls this sending, or null
    bool begun_ = false;  // Radio has said that it's sending it
    int turn_ = 0;        // answers to an earlier one are too late
    std::chrono::steady_clock::time_point began_, until_;
    std::unique_ptr<Player> player_;
    // When PipeWire last asked for a piece of it. Shared, because that is on its own thread.
    std::shared_ptr<std::atomic<std::chrono::steady_clock::time_point>> moved_;
    Loop::Id holding_ = 0, timer_ = 0;
};
}  // namespace ox
