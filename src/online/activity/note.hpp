#pragma once
// What a report's note says between the lines. People write what they like: "CQ POTA DE-0123 tnx", "qrt",
// "FT8 -12 dB", "up 5".
#include <cstdint>
#include <string>

namespace ox::online::activity {
struct Reference {
    std::string kind, reference;  // "park", "DE-0123"
};
// The first hill, park and so on that is named in it, or nothing. Islands (EU-005) don't count: whoever is on
// one hasn't gone there for it.
Reference reference_in(const std::string& note);

// Whether it says that the station has stopped.
bool says_over(const std::string& note);

// How it's sent, as Radio names it, but all digital modes are "digital". said is the site's own word: "CW",
// "SSB", "DIGI", "FT8", or nothing. Then the note counts, and then what is usual on that frequency.
std::string mode_of(const std::string& said, const std::string& note, int64_t hz, int region);
}  // namespace ox::online::activity
