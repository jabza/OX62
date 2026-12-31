#pragma once
// Protects the transmitter from an antenna that doesn't match, by lowering the power. It works for the hand
// microphone too, because the chip takes a new power while it sends.
#include <chrono>
#include <optional>

namespace ox::radio {
class AntennaGuard {
public:
    using Time = std::chrono::steady_clock::time_point;

    // For each packet. set_watts is what the power is set to now. True when most() changed. In Morse the chip
    // says between two letters that it receives, so a transmission ends when that has lasted for a second.
    bool reading(Time now, bool sending, double watts, double swr, double set_watts);
    // The most to send with until this transmission ends, or nothing while all is well.
    std::optional<double> most() const { return most_; }

private:
    std::optional<double> most_;
    std::optional<Time> began_, last_;  // the first and the latest packet of this transmission
    std::chrono::milliseconds bad_{0};  // how long it sent into a bad antenna, pauses left out
};
}  // namespace ox::radio
