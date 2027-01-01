#pragma once
// Protects the transmitter from an antenna that doesn't match, by lowering the power, and in the end by not
// sending at all. It works for the hand microphone too, because the chip takes a new power while it sends.
#include <chrono>
#include <optional>

namespace ox::radio {
class AntennaGuard {
public:
    using Time = std::chrono::steady_clock::time_point;

    // For each packet. set_watts is what the power is set to now. True when most() or hopeless() changed. In
    // Morse the chip says between two letters that it receives, so a transmission ends when that has lasted
    // for a second.
    bool reading(Time now, bool sending, double watts, double swr, double set_watts);
    // The most to send with until this transmission ends, or nothing while all is well.
    std::optional<double> most() const { return most_; }
    // The match stays very bad with the least power too, as without any antenna, so this transmission ends.
    bool hopeless() const { return hopeless_; }

private:
    std::optional<double> most_;
    std::optional<Time> began_, last_;       // the first and the latest packet of this transmission
    std::chrono::milliseconds bad_{0};       // how long it sent into a bad antenna, pauses left out
    std::chrono::milliseconds very_bad_{0};  // and with the least power into a very bad one
    bool hopeless_ = false;
};
}  // namespace ox::radio
