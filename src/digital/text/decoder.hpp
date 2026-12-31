#pragma once
// What turns the sound of one signal into letters. There is one each for RTTY, PSK and Olivia. None of them
// knows about threads, the screen or the radio. All take 12,000 samples a second, in pieces of any length.
#include <functional>
#include <span>

namespace ox::digital::text {
struct Letter {
    char text;  // 0 when it is only there to fill the time
    // Both from 0 to 1: how well the last second or so can be read, and how sure this letter is.
    float heard, sure;
    // Where it stands there was nothing yet, and a loud signal comes after it. Nothing to begin with.
    bool too_early = false;
};

class Decoder {
public:
    using Found = std::function<void(const Letter&)>;
    virtual ~Decoder() = default;
    virtual void feed(std::span<const float> sound) = 0;
    // The middle of the signal. The decoder follows one that drifts, and finds one that it was put beside.
    virtual float hz() const = 0;
    // For those that say nothing at all unless they are certain: whether they should be.
    virtual void certain(bool) {}
};
}  // namespace ox::digital::text
