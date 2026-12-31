#pragma once
// Cuts what is heard into turns, by the clock.
#include <functional>
#include <optional>
#include <span>

#include "digital/reader.hpp"
#include "digital/turn_clock.hpp"

namespace ox::digital {
class TurnCutter {
public:
    struct To {
        std::function<void(const Turn&)> begins;
        std::function<void(std::span<const float>)> sound;  // from the turn's very beginning, without a hole
        std::function<void()> ends;                         // as much of it as is wanted is in
    };
    // wanted_s: only so much of each turn's sound is wanted.
    TurnCutter(double turn_s, double wanted_s, To to);

    void hear(const Sound& piece);
    // The turn that is coming in is of no use any more, and doesn't end. The rest of it counts as a turn of
    // its own when only a little of it is over, and is left out otherwise.
    void moved() { turn_.reset(); }

private:
    void take(const Turn& turn, size_t at, std::span<const float> samples);
    void silence(size_t samples);
    void give(std::span<const float> samples);

    double turn_s_;
    size_t whole_, wanted_, may_miss_;  // samples
    To to_;
    std::optional<Turn> turn_;
    size_t have_ = 0;
};
}  // namespace ox::digital
