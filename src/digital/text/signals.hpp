#pragma once
// Which signals of one kind can be heard now, for Next signal and for settling on one.
#include <span>
#include <vector>

namespace ox::digital::text {
class Signals {
public:
    virtual ~Signals() = default;
    virtual void feed(std::span<const float> sound) = 0;
    // The middle of each, lowest first.
    virtual std::vector<float> now() const = 0;

    static constexpr float low_hz = 300, high_hz = 2700;
};
}  // namespace ox::digital::text
