#pragma once
// Finds a free place in the sound, going by how loud each part of it was in this turn and the one before: in
// one of them the even stations send, and in the other the odd ones.
#include <array>
#include <optional>
#include <vector>

#include "digital/reader.hpp"

namespace ox::digital {
class Quiet {
public:
    void follow(double turn_s);  // forgets everything
    void hear(const Sound& piece);
    // What was heard belongs to another frequency.
    void moved();

    // Where a mark goes, so that this much from it on is the quietest there is with the mark between the two
    // frequencies. Nothing before a turn's worth was heard.
    std::optional<float> place(float width_hz, float from_hz, float to_hz) const;
    // Two turns' worth went into it.
    bool certain() const { return now_.blocks + before_.blocks >= 2 * turn_blocks(); }

private:
    static constexpr size_t block = 1024;  // samples: 85 ms, and 11.7 Hz
    struct Heard {
        std::array<double, block / 2> power{};
        double blocks = 0;
    };
    double turn_blocks() const;
    void add();

    double turn_s_ = 15, turn_ = 0;
    std::vector<float> samples_;
    Heard now_, before_;
};
}  // namespace ox::digital
