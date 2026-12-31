#pragma once
// Finds Olivia in the whole band by its code, as in a spectrum it looks like noise with an edge.
#include <cstdint>
#include <vector>

#include "olivia_fit.hpp"
#include "olivia_tones.hpp"
#include "signals.hpp"

namespace ox::digital::text {
class OliviaSignals : public Signals {
public:
    explicit OliviaSignals(const OliviaKind& kind);
    void feed(std::span<const float> sound) override { tones_.feed(sound); }
    std::vector<float> now() const override;

private:
    void hear(std::span<const float> powers);

    static constexpr int steps = 2;  // a tone: half as many as the decoder has, in time and in frequency
    static constexpr int block = olivia::block * steps;
    OliviaFit fit_;
    float width_hz_;
    size_t wide_, places_;
    std::vector<float> usual_;
    std::vector<float> bits_;  // of the last block: [step of time][place][bit]
    std::vector<float> fits_;  // [step of time][place]
    int64_t now_ = 0;
    OliviaTones tones_;
};
}  // namespace ox::digital::text
