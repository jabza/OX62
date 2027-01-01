#pragma once
// What you key yourself, read from the tone the radio chip makes for it. While the chip keys, it takes the
// receiver away from Linux and gives this tone instead, very quietly and with silence round it (measured with
// OpenX6X00 on an X6200: src/cw_own_tone.h there). That's how it's told from the band, which comes back
// between two words: nothing but one tone, at its own strength.
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>

#include "key_timing.hpp"

namespace ox::morse {
class OwnKey {
public:
    // Gets each letter when it ends, "<AR>" or "<?>" too, and " " when a word does.
    using Told = std::function<void(const std::string& letter)>;
    explicit OwnKey(Told told) : told_(std::move(told)) {}

    // As on KEY. volume is 0 to 100.
    void tone(float hz, int volume);
    void expect(double wpm) { timing_.expect(wpm); }
    // Counts only when it's on. What came in the last moments before is taken too, back to where the band was
    // heard: Radio says a bit late that somebody keys. When it goes off, the letter under way has ended.
    void on(bool on);
    void drop();  // off, and the letter under way doesn't count
    void hear(std::span<const float> sound);

    bool down() const { return down_; }
    double down_ms() const { return down_ ? static_cast<double>(n_ - down_at_) * piece_ms : 0; }
    double wpm() const { return timing_.wpm(); }
    bool heard_speed() const { return timing_.heard_speed(); }  // it's more than what was expected

private:
    struct Piece {
        float power = 0;                   // of the tone
        bool only = false, quiet = false;  // there is nothing else, or nothing at all
    };
    static constexpr int hop = 8, pieces = 4;  // 2 ms, and a look at the last 8
    static constexpr double piece_ms = 2;
    static constexpr size_t past = 300;  // pieces of 2 ms
    Piece look() const;
    void count(const Piece& p);
    void edge(bool down, double at_ms);
    void say();

    Told told_;
    KeyTiming timing_;
    std::vector<Sign> signs_;
    std::string code_;

    float step_ = 0;  // of the tone's turn from sample to sample
    float turn_ = 0;
    float weakest_ = 0, strongest_ = 0;  // the tone's power can be
    struct Sum {
        float cos = 0, sin = 0, power = 0;      // of the sound
        float sound = 0, cosine = 0, sine = 0;  // and plain, to take out what is the same in every sample
    };
    std::array<Sum, pieces> sums_{};
    int in_sum_ = 0, sum_ = 0;

    std::array<Piece, past> heard_{};
    uint64_t n_ = 0, down_at_ = 0;  // pieces that were heard, in all and when it went down
    bool on_ = false, down_ = false;
    float peak_ = 0;
    int only_ = 0;  // so many in a row were nothing but the tone
};
}  // namespace ox::morse
