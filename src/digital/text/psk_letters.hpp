#pragma once
// The ways a letter of PSK can go on, bit by bit, and how likely each of them is.
#include <array>
#include <vector>

namespace ox::digital::text {
struct PskPlace {
    std::array<int, 2> next = {-1, -1};  // after a 0 and after a 1. -1: no letter goes on like that
    int letter = -1;                     // which one has ended, when a 0 comes
    // The logarithm, for text in small letters and in capitals.
    std::array<std::array<float, 2>, 2> likely{};
};

struct PskLetters {
    PskLetters();
    std::vector<PskPlace> places;  // the first one is between two letters
    int carrier;                   // the place in which only 1s come: a bare carrier
};
}  // namespace ox::digital::text
