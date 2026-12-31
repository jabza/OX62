#include "references.hpp"

#include <regex>

namespace ox {
// The shapes, and the order they have to be tried in, are from OpenX6X00's src/field/flog.c,
// field_ref_prog(). Parks have 4 or 5 figures here, and islands are new.
std::string kind_of_place(const std::string& reference) {
    static const struct {
        std::regex shape;
        const char* kind;
    } shapes[] = {
        {std::regex("X[0-9]{5}"), "mill"},                          // X42018
        {std::regex("[A-Z]{3} [0-9]{3,4}[A-Z]?"), "lighthouse"},    // BEL 002
        {std::regex(".{0,4}|[^-]*|.*[^A-Z0-9/-].*"), ""},           // nothing below looks like this
        {std::regex("B/.*"), "bunker"},                             // B/G-0070
        {std::regex(".*/.*"), "hill"},                              // I/LO-123
        {std::regex("..-H.*"), "history"},                          // RO-H0390
        {std::regex("[^-]+FF-.*"), "nature"},                       // DLFF-0123
        {std::regex("LL[A-Z]{2}-[0-9]{4,5}"), "lake"},              // LLPL-0001
        {std::regex("[^-]{2,4}R-[0-9]{4}"), "tower"},               // OKR-0150
        {std::regex("[^-]{1,3}-0[0-9]{4}|I-[0-9]{5}"), "castle"},   // DL-01156
        {std::regex("(AF|AN|AS|EU|NA|OC|SA)-[0-9]{3}"), "island"},  // EU-005
        {std::regex("[A-Z]{3}-[0-9]{3,4}[A-Z]?"), "lighthouse"},    // BEL-002
        {std::regex(".+-[0-9]{4,5}"), "park"},                      // DE-0123
    };
    // "US-0001@US-ME,US-0002": the area behind it, or the second of two, changes nothing.
    const std::string first = reference.substr(0, reference.find_first_of("@,"));
    if (first.size() > 40) return "";
    for (const auto& s : shapes)
        if (std::regex_match(first, s.shape)) return s.kind;
    return "";
}
}  // namespace ox
