#pragma once
// Records your voice for a message, from the hand microphone.
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "speaker.hpp"

namespace ox {
class Dictation {
public:
    // changed is called as the level changes. tell gets a sentence when it stopped by itself.
    Dictation(Loop& loop, Speaker& speaker, std::function<void()> changed,
              std::function<void(const std::string&)> tell);

    // done gets the recording, ready to send, when it's kept.
    void start(int n, int rate, std::function<void(std::vector<float>)> done);
    void stop(bool keep);
    // From Radio's state: whether what it hears is the hand microphone now, and no longer the receiver.
    void hears_mic(bool now);
    // Forgets it, and says why.
    void stop_because(const std::string& sentence);
    int n() const { return n_; }  // 0 when nothing is being recorded
    json now() const;             // null, or {n, state, left_s, level_db}

private:
    using Moment = std::chrono::steady_clock::time_point;
    void heard(std::span<const float> samples, Moment from);
    void end();

    Loop& loop_;
    Speaker& speaker_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> tell_;
    int n_ = 0, rate_ = 0;
    std::function<void(std::vector<float>)> done_;
    std::unique_ptr<Listener> listener_;
    std::vector<float> samples_;
    std::optional<Moment> mic_since_;  // what was heard before this was the receiver
    Loop::Id waits_for_mic_ = 0;
    double level_db_ = -100;
    bool heard_something_ = false;
};
}  // namespace ox
