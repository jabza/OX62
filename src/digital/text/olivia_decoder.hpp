#pragma once
// Reads Olivia. Where the blocks of two seconds begin, and how far beside the middle the signal is, up to
// 125 Hz, is looked for all the time. The letters of a block come a second after its end.
#include <cstdint>
#include <span>
#include <vector>

#include "decoder.hpp"
#include "olivia_fit.hpp"
#include "olivia_tones.hpp"

namespace ox::digital::text {
class OliviaDecoder : public Decoder {
public:
    OliviaDecoder(const OliviaKind& kind, float middle_hz, Found found);
    void feed(std::span<const float> sound) override { tones_.feed(sound); }
    float hz() const override;
    void certain(bool yes) override { certain_ = yes; }

private:
    static constexpr int block = olivia::block * OliviaTones::steps;  // in steps of time
    static constexpr int kept = 8 * block;
    static constexpr int margin = 4 * OliviaTones::steps;  // to each side, in steps of frequency
    static constexpr int places = 2 * margin + 1;

    void hear(std::span<const float> powers);
    void find(size_t phase);
    void read(int64_t end);
    bool read_one(int64_t end);
    const float* powers(int64_t step) const;

    Found found_;
    int count_;  // of tones
    size_t wide_;
    float middle_;
    bool certain_ = true;
    OliviaFit fit_;
    std::vector<float> powers_;  // [step of time][step of frequency]
    std::vector<float> usual_;   // [step of frequency]
    std::vector<float> bits_;    // of the last block: [step of time][place][bit]
    std::vector<float> fits_;    // [step of time][place]
    int64_t now_ = 0, read_ = -1'000'000;
    int best_phase_ = -1;
    size_t best_place_ = 0;
    float best_ = 0;
    OliviaTones tones_;
};
}  // namespace ox::digital::text
