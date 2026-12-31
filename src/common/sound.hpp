#pragma once
// Hearing the receiver and playing something, through PipeWire. The places to name:
//
//   ox62.radio    what the receiver hears, after the filter and before the volume
//   ox62.speaker  played to the person
//   ox62.send     goes on the air, while Radio is sending for you
//
// Everything is mono. PipeWire changes the rate to the one you ask for. Both classes wait for PipeWire when
// it isn't there yet, and come back by themselves when it restarts.
//
// PipeWire has one thread of its own in the program, started by the first Listener or Player. The functions
// you give run on it, unless it says otherwise. They have to be quick there, because every sound in the
// program waits for them.
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "loop.hpp"

namespace ox {
class SoundStream;

class Listener {
public:
    using Heard = std::function<void(std::span<const float>)>;
    using Heard16 = std::function<void(std::span<const int16_t>)>;
    // Also with the moment its first sample was heard, as near as PipeWire knows. It wavers by some
    // milliseconds from piece to piece. A gap between two of them is sound that was lost.
    using HeardAt = std::function<void(std::span<const float>, std::chrono::steady_clock::time_point)>;

    // fn gets each piece as it comes, about 20 ms long. With a loop it runs there instead, on a
    // copy, and may take its time.
    Listener(const std::string& node, int rate, Heard fn, Loop* loop = nullptr);
    Listener(const std::string& node, int rate, Heard16 fn, Loop* loop = nullptr);
    Listener(const std::string& node, int rate, HeardAt fn, Loop* loop = nullptr);
    ~Listener();  // fn isn't called any more once this returns
    Listener(const Listener&) = delete;
    Listener& operator=(const Listener&) = delete;

private:
    std::shared_ptr<void> alive_ = std::make_shared<char>();
    std::unique_ptr<SoundStream> stream_;
};

class Player {
public:
    // Puts the next samples in, and answers how many. Fewer than there is room for means that this was the
    // end.
    using Fill = std::function<size_t(std::span<float>)>;
    static Fill all_of(std::vector<float> samples);
    // Also with the moment the first of them will be played, as near as PipeWire knows.
    using FillFor = std::function<size_t(std::span<float>, std::chrono::steady_clock::time_point)>;

    // done is called on the loop when everything has really been played, down to the last sample in the sound
    // card. Destroying the player before that stops the sound at once, and then done isn't called.
    Player(Loop& loop, const std::string& node, int rate, Fill fill, std::function<void()> done = {});
    Player(Loop& loop, const std::string& node, int rate, FillFor fill, std::function<void()> done = {});
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

private:
    std::shared_ptr<void> alive_ = std::make_shared<char>();
    std::unique_ptr<SoundStream> stream_;
};
}  // namespace ox
