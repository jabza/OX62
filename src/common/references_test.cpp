#include "references.hpp"

#include "check.hpp"

using namespace ox;

int main() {
    const char* known[][2] = {
        {"G/AB-123", "hill"},
        {"DE-0123", "park"},
        {"US-10123", "park"},
        {"EU-005", "island"},
        {"DLFF-0123", "nature"},
        {"B/PA-0123", "bunker"},
        {"RO-H0390", "history"},
        {"LLPL-0001", "lake"},
        {"OKR-0150", "tower"},
        {"DL-01156", "castle"},
        {"X42018", "mill"},
        {"BEL-002", "lighthouse"},
        {"BEL 002", "lighthouse"},
        {"DE-12", ""},
        {"DE-123456", ""},
        {"JO62", ""},
        {"", ""},
        {"DE-01x3", ""},
        {"XX-005", ""},
        {"US-0001@US-ME", "park"},
        {"US-0001,US-10123", "park"},
        {"@", ""},
    };
    for (const auto& [reference, kind] : known) CHECK(kind_of_place(reference) == kind);
    CHECK(kind_of_place(std::string(100'000, '-')) == "");
    return checks_failed();
}
