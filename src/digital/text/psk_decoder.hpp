#pragma once
// Reads PSK31 and PSK63. It doesn't go bit by bit: it keeps the most likely rows of letters, each with its
// own idea of how strong the signal is and of its phase. So a fade, or noise on one bit, is settled by the
// bits around it. A letter comes about a second after it was sent.
#include <array>
#include <cstdint>
#include <vector>

#include "decoder.hpp"
#include "psk_letters.hpp"
#include "psk_symbols.hpp"

namespace ox::digital::text {
class PskDecoder : public Decoder {
public:
    PskDecoder(float baud, float middle_hz, Found found);
    void feed(std::span<const float> sound) override { symbols_.feed(sound); }
    float hz() const override { return symbols_.hz(); }

private:
    static constexpr size_t speeds = 3;  // at which a row follows the signal
    struct Row {
        int place = 0;  // in the letters
        bool capitals = false, one = true;
        float sign = 1, sign_before = 1;  // of its last two symbols
        size_t speed = 0;
        Complex signal = 0;            // as it is without the signs
        float missed = 0;              // what the last symbol had that it didn't expect
        float score = 0, promise = 0;  // promise: with a first look at the newest symbol, too
        int last = -1;                 // of its letters
    };
    struct Ended {
        char text;
        int64_t at;
        int before;  // the letter before it in the same row
    };

    void hear(Complex symbol);
    void go_on(const Row& row, Complex symbol);
    void choose();
    void learn();
    void give();
    void give(const Ended& letter);
    void forget();
    int keep(int letter, std::vector<Ended>& letters, std::vector<int>& moved);
    int back_to(int letter, int64_t at) const;
    float foreseen(int64_t from, int64_t to) const;
    bool steady(int64_t from, int64_t to, float heard) const;
    float alike(int64_t from, int64_t to, int64_t apart) const;
    float mean_power(int64_t from, int64_t to) const;

    Found found_;
    PskLetters letters_;
    std::vector<Row> rows_, next_;  // the best first
    std::vector<Ended> ended_;
    std::vector<char> seen_;
    std::array<float, speeds> noise_{};
    Complex before_ = 0;
    int64_t now_ = 0, given_ = 0;  // in symbols
    // Of the last symbols: their power, and how much of it the best row foresaw.
    std::array<float, 256> power_{}, right_{};
    PskSymbols symbols_;
};
}  // namespace ox::digital::text
