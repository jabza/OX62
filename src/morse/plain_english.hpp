#pragma once
// What a message says in plain English, for somebody who doesn't know the short words of Morse: "UR 579 NAME
// HANS HW?" is "Your report is 579, name Hans, how do you hear me?". It's put together from a list,
// data/morse-words.json, and nothing is guessed: a word that isn't in it comes as it was sent.
#include <string>
#include <vector>

#include "common/bus.hpp"

namespace ox::morse {
class PlainEnglish {
public:
    PlainEnglish() = default;                        // knows no word
    explicit PlainEnglish(const std::string& file);  // the list. Throws when it can't be read

    // names: those that are known already, which get a capital too. Empty when there is nothing but callsigns
    // and a CQ in it.
    std::string of(const std::string& message, const std::vector<std::string>& names = {}) const;

private:
    struct Entry {
        std::vector<std::string> morse;
        std::string means;
        bool starts = false;  // a new piece, so a comma comes before it
        bool name = false;    // comes after it
    };
    const Entry* at(const std::vector<std::string>& words, size_t i) const;
    std::vector<Entry> entries_;  // the longest first
};

// The words of a message with what is only there for the two stations taken off at both ends: callsigns, DE,
// K. Empty for a message of callsigns, and for a CQ.
std::vector<std::string> said_in(const std::string& message);
}  // namespace ox::morse
