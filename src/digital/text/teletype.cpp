// The American table and the way of sending the shifts are from OpenX6X00 (LGPL-2.1-or-later): src/rtty_tx.c.
#include "teletype.hpp"

#include <algorithm>
#include <array>

namespace ox::digital::text {
namespace {
constexpr std::array<RttyKind, 3> kinds = {
    {{"ham", 45.45f, 170, false}, {"reversed", 45.45f, -170, false}, {"weather", 50, -450, true}}};
constexpr std::string_view letters("\0E\nA SIU\rDRJNFCKTZLWHYPQOBG\0MXV\0", 32);
constexpr std::string_view american("\0003\n- \00087\r$4',!:(5\")2#6019?&\0./;\0", 32);
constexpr std::string_view international("\0003\n- '87\r\0004\0,\0:(5+)2\0006019?\0\0./=\0", 32);
static_assert(letters.size() == 32 && american.size() == 32 && international.size() == 32);
}  // namespace

const RttyKind* rtty_kind(std::string_view name) {
    const auto it =
        std::find_if(kinds.begin(), kinds.end(), [&](const RttyKind& k) { return k.name == name; });
    return it == kinds.end() ? nullptr : &*it;
}

namespace teletype {
char character(int code, bool figures, bool weather) {
    const auto at = static_cast<size_t>(code & 31);
    return !figures ? letters[at] : weather ? international[at] : american[at];
}

Coded coded(std::string_view text, bool weather) {
    const std::string_view figures = weather ? international : american;
    Coded all;
    std::optional<int> shift = to_letters;  // a transmission begins with it
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c == '\0' || c == '\r') continue;
        std::vector<int> codes;
        if (c == '\n') {
            codes = {carriage_return, new_line};
        } else if (c == ' ') {
            codes = {space};
            // Some receivers go back to letters at a space and some don't, so the next one gets its shift
            // again.
            if (shift == to_figures) shift.reset();
        } else {
            size_t code = letters.find(c);
            const int needed = code == letters.npos ? to_figures : to_letters;
            if (needed == to_figures) code = figures.find(c);
            if (code == figures.npos) continue;
            if (shift != needed) codes.push_back(needed);
            shift = needed;
            codes.push_back(static_cast<int>(code));
        }
        all.text += c;
        all.codes.push_back(codes);
    }
    return all;
}
}  // namespace teletype
}  // namespace ox::digital::text
