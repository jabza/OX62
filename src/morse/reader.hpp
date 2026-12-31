#pragma once
// What turns the sound of Morse into letters. Today that is DeepCW; a better one can take its place.
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace ox::morse {
struct Letter {
    char text;  // a capital, a figure, one of ,./? or ' ' between words
    bool sure;  // won't change any more
    double at;  // when it was heard: seconds of sound since forget(), one dot after the letter's end
    float likely = 0;  // of a sure one, the log of how likely it's this one and nothing else; 0 at best
};

class Reader {
public:
    virtual ~Reader() = default;
    virtual void forget() = 0;
    virtual void hear(std::span<const float> sound) = 0;
    // Takes its time. Gives the letters that became sure since the last call, then all that aren't yet, as
    // they look now. With last, everything heard so far becomes sure and is forgotten.
    virtual std::vector<Letter> read(float tone_hz, bool last) = 0;
};

// e04's DeepCW, its narrow model. Throws when the weights can't be read.
std::unique_ptr<Reader> deepcw_reader(const std::string& weights);
}  // namespace ox::morse
