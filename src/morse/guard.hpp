#pragma once
// Whether letters that were read were really keyed. A reader finds letters in RTTY, a voice or the ticks of a
// time station too. Three things give those away: the letters don't come in the rhythm of one speed, the
// sound doesn't hold the marks the letters are made of, or other tones take turns with the one that was read.
#include <span>
#include <vector>

#include "finder.hpp"
#include "reader.hpp"

namespace ox::morse {
// How long a dot is, for each letter but the first, from when it and the one before came. A letter's place is
// known to a third of a dot, so this holds for every way of keying.
std::vector<double> dots_s(std::span<const Letter> letters);

struct Proof {
    int letters = 0;   // how many of the last ones come in one rhythm, 0 for none
    int elements = 0;  // the dots and dashes in them
    float uneven = 0;  // the longest of their dots as a part of the shortest
    float dot_s = 0;
    float fits = 0;      // how well the loudness around the tone follows their dots and dashes, 1 at best
    float turns = 0;     // the same for the other tone that does so most, below 0 for one that fills the gaps
    float together = 0;  // and above 0 for one that comes along
    float beside = 0;    // and for the two 50 Hz to its sides
    bool morse = false;
};
// The letters and spaces that two readings agree on, at most 8 seconds of them. sound begins at from_s,
// counted as the letters are. known: somebody was read here a moment ago.
Proof prove(std::span<const Letter> letters, std::span<const float> sound, double from_s, float tone_hz,
            bool known);
}  // namespace ox::morse
