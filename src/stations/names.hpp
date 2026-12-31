#pragma once
// Which name belongs to a frequency: every list asked in turn, and the first that knows it wins.
#include <set>
#include <string>
#include <vector>

#include "sources.hpp"

namespace ox::stations {
struct Name {
    std::string name;
    // "memory", "local", "broadcast", "volmet", "utility", "special", "aircraft", "activity", "birdie",
    // "digital", "calling" or "band"
    std::string kind;
    std::string detail, mode;  // may be empty
    int64_t hz = 0;            // where the list has it, which can be a little beside the dial
};

// The kinds that are wanted. Empty: all of them.
using Kinds = std::set<std::string>;

// "20m", "Medium wave", "FM", or empty outside every band.
std::string band_title(int64_t hz, int region);

Name name_at(int64_t hz, const Sources& from, const Kinds& kinds = {});

// What to write in the waterfall between two frequencies, lowest first. Of more than max, the more important
// ones.
std::vector<Name> names_between(int64_t from_hz, int64_t to_hz, const Sources& from, const Kinds& kinds,
                                size_t max);
}  // namespace ox::stations
