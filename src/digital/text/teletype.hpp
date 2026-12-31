#pragma once
// The code of radio teletype: five bits a letter, and each code means a letter or a figure, depending on
// which shift came last.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ox::digital::text {
struct RttyKind {
    std::string_view name;  // as in Mode's kinds
    float baud, shift_hz;   // below 0: the mark is the lower tone
    bool weather;  // the international figures, which weather services use, and not the American ones
};
// nullptr when there is none of that name.
const RttyKind* rtty_kind(std::string_view name);

namespace teletype {
constexpr int to_figures = 27, to_letters = 31, space = 4, new_line = 2, carriage_return = 8;
// 0 for a code that shows nothing.
char character(int code, bool figures, bool weather);

// The codes for a text, one row for each of its characters. What can't be sent is left out of both.
struct Coded {
    std::string text;
    std::vector<std::vector<int>> codes;
};
Coded coded(std::string_view text, bool weather);
}  // namespace teletype
}  // namespace ox::digital::text
