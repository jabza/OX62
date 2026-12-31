#pragma once
// Reads RTTY. It doesn't go bit by bit: it looks for the most likely row of letters over the last second or
// so, each with its start and stop bits. So one bad bit doesn't throw the reading out of step. A letter comes
// 0.8 s after it was sent.
#include <array>
#include <cstdint>
#include <vector>

#include "decoder.hpp"
#include "rtty_tones.hpp"

namespace ox::digital::text {
class RttyDecoder : public Decoder {
public:
    RttyDecoder(const RttyKind& kind, float middle_hz, Found found);
    void feed(std::span<const float> sound) override { tones_.feed(sound); }
    float hz() const override { return tones_.hz(); }

private:
    static constexpr int steps = RttyTones::steps;              // a bit
    static constexpr int letter_steps = 7 * steps + steps / 2;  // start, 5 bits, 1.5 stop bits
    static constexpr int kept = 4096;

    // A row of letters ends in one of four ways: in letters or in figures, and with a letter that is just
    // over or with the line at rest.
    struct Way {
        float score = -1e30f;
        bool any = false;                             // it can be reached at all
        bool from_figures = false, from_end = false;  // the way before it
        int slip = 0;                                 // so many steps shorter than usual
        int code = -1;                                // of the letter that is just over
    };
    struct Step {
        RttyTones::Bit heard{};
        float is_mark = 0;  // 0 to 1, a first guess
        float mark_over_space = 0;
        std::array<std::array<Way, 2>, 2> ways;  // [figures][just over]
    };

    void hear(const RttyTones::Bit& bit);
    void weigh(int64_t k);
    void rest(int64_t k);
    void end_letter(int64_t k, int slip);
    void keep_small(int64_t k);
    void give(int64_t k);
    void give_letter(int64_t end, int code, bool figures);
    void follow(int64_t end);
    bool two_tones(int64_t to) const;
    float heard(int64_t from, int64_t to) const;
    float sure(int64_t end, int code) const;
    Step& at(int64_t k) { return steps_[static_cast<size_t>(k & (kept - 1))]; }
    const Step& at(int64_t k) const { return steps_[static_cast<size_t>(k & (kept - 1))]; }

    Found found_;
    bool weather_;
    double baud_;
    std::array<std::array<float, 32>, 2> usual_;  // [figures][code], the logarithm
    std::vector<Step> steps_ = std::vector<Step>(kept);
    int64_t now_ = 0;     // steps heard
    int64_t given_ = -1;  // where the last letter that was given ended
    int64_t good_ = -100'000;
    float noise_ = 0, mark_ = 0, space_ = 0;  // the usual power of each
    RttyTones tones_;
};
}  // namespace ox::digital::text
