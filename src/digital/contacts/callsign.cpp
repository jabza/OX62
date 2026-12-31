// The shape of a callsign as in OpenX6X00 (LGPL-2.1-or-later): src/cw_parse.c.
#include "callsign.hpp"

#include <algorithm>
#include <vector>

namespace ox::digital::contacts {
namespace {
bool digit(char c) {
    return c >= '0' && c <= '9';
}
bool letter(char c) {
    return c >= 'A' && c <= 'Z';
}

// A prefix, a digit, one to four letters. The prefix is one or two letters (G, DL), a letter and a digit
// (S5), or a digit and one or two letters (2E, 3DA).
bool plain(std::string_view s) {
    size_t end = s.size();
    while (end > 0 && letter(s[end - 1])) --end;
    const size_t letters = s.size() - end;
    if (letters < 1 || letters > 4 || end < 2 || !digit(s[end - 1])) return false;
    const std::string_view p = s.substr(0, end - 1);
    // Special ones for an anniversary have more digits: II2025ABC, R90XYZ.
    const size_t first = std::min(p.find_first_of("0123456789", 1), p.size());
    if (!std::all_of(p.begin() + static_cast<std::ptrdiff_t>(first), p.end(), digit) || p.size() > 6)
        return false;
    const std::string_view q = p.substr(0, first);
    if (q.size() == 1) return letter(q[0]) || (digit(q[0]) && first < p.size());
    if (q.size() == 2) return letter(q[0]) || letter(q[1]);
    return q.size() == 3 && digit(q[0]) && letter(q[1]) && letter(q[2]);
}

std::vector<std::string_view> parts_of(std::string_view call) {
    std::vector<std::string_view> parts;
    for (size_t at = 0; at <= call.size();) {
        const size_t end = std::min(call.find('/', at), call.size());
        parts.push_back(call.substr(at, end - at));
        at = end + 1;
    }
    return parts;
}

// As FT8 packs them: one or two characters with a letter, a digit, one to three letters.
bool packs(std::string_view s) {
    if (s.starts_with("3DA0")) s = s.substr(1);  // the two countries that FT8 makes room for
    if (s.size() > 3 && s.starts_with("3X") && letter(s[2])) s = s.substr(1);
    size_t end = s.size();
    while (end > 0 && letter(s[end - 1])) --end;
    const size_t letters = s.size() - end;
    if (letters < 1 || letters > 3 || end < 2 || end > 3 || !digit(s[end - 1])) return false;
    const std::string_view p = s.substr(0, end - 1);
    return p.size() == 1 ? letter(p[0]) : letter(p[0]) || letter(p[1]);
}

// 'P', 'R', or 0 without either.
char short_ending(std::string_view call) {
    if (call.ends_with("/P")) return 'P';
    return call.ends_with("/R") ? 'R' : '\0';
}
}  // namespace

std::string base_call(std::string_view call) {
    std::string_view best;
    for (const std::string_view part : parts_of(call))
        if (plain(part) && part.size() > best.size()) best = part;
    return std::string(best.empty() ? call : best);
}

bool is_callsign(std::string_view word) {
    if (word.size() < 3 || word.size() > 11) return false;
    const auto parts = parts_of(word);
    return parts.size() <= 3 && std::none_of(parts.begin(), parts.end(), [](auto p) { return p.empty(); }) &&
           std::all_of(word.begin(), word.end(), [](char c) { return digit(c) || letter(c) || c == '/'; }) &&
           std::any_of(parts.begin(), parts.end(), plain);
}

bool same_station(std::string_view a, std::string_view b) {
    return !a.empty() && !b.empty() && base_call(a) == base_call(b);
}

bool usual_form(std::string_view call) {
    return packs(short_ending(call) ? call.substr(0, call.size() - 2) : call);
}

bool can_talk(std::string_view a, std::string_view b) {
    return usual_form(a) || usual_form(b);
}
}  // namespace ox::digital::contacts
