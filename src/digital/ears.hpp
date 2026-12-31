#pragma once
// What the receiver hears, from the radio's sound, with the time of every sample. What is lost on the way,
// because PipeWire was away or this program was held up, comes as silence of the same length. So a decoder
// that counts samples is never out of step.
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "common/sound.hpp"
#include "reader.hpp"
#include "turn_clock.hpp"

namespace ox::digital {
// Puts the pieces one behind the other. PipeWire's moment for each wavers by some milliseconds, and the sound
// card's clock isn't quite the computer's, so it isn't just taken as it is.
class Joiner {
public:
    using Moment = std::chrono::steady_clock::time_point;
    Joiner(const Clock& clock, std::function<void(const Sound&)> joined)
        : clock_(clock), joined_(std::move(joined)) {}
    // at is when the first sample was heard.
    void piece(std::span<const float> samples, Moment at);

private:
    void silence(size_t samples);
    void give(std::span<const float> samples);

    const Clock& clock_;
    std::function<void(const Sound&)> joined_;
    // Where the next sample belongs, on the clock that nobody sets. Empty before the first one.
    std::optional<Moment> next_;
    std::optional<double> next_time_;  // the same in UTC as it was then, to see that the clock was set
};

class Ears {
public:
    // heard gets each piece on the loop. deaf is told when nothing has come for 5 seconds, and when it comes
    // again.
    Ears(Loop& loop, const Clock& clock, std::function<void(const Sound&)> heard,
         std::function<void(bool)> deaf, const std::string& node = "ox62.radio");
    ~Ears();
    Ears(const Ears&) = delete;
    Ears& operator=(const Ears&) = delete;

private:
    void look();

    Loop& loop_;
    Joiner joiner_;
    std::function<void(bool)> deaf_;
    std::chrono::steady_clock::time_point last_;
    bool is_deaf_ = false;
    Loop::Id timer_ = 0;
    std::unique_ptr<Listener> listener_;
};
}  // namespace ox::digital
