// The shape of a callsign as in OpenX6X00 (LGPL-2.1-or-later): src/cw_parse.c.
#include "callsigns.hpp"

#include <algorithm>
#include <utility>

#include "english.hpp"

namespace ox::digital::text {
namespace {
// How sure each letter has to be. Of the callsigns that counted in test sound, 1 in 100 was wrong with these.
constexpr float sure_twice = .5f, sure_after_de = .9f;
constexpr size_t longest = 12;  // "3DA/Q0ABC/QRP" isn't worth more
constexpr size_t most_words = 500;

// A prefix, a digit, one to four letters. The prefix is one or two letters (G, DL), a letter and a digit
// (S5), or a digit and one or two letters (2E, 3DA).
bool plain(std::string_view s) {
    size_t end = s.size();
    while (end > 0 && capital(s[end - 1])) --end;
    const size_t letters = s.size() - end;
    if (letters < 1 || letters > 4 || end < 2 || !digit(s[end - 1])) return false;
    const std::string_view p = s.substr(0, end - 1);
    if (p.size() == 1) return capital(p[0]);
    if (p.size() == 2) return capital(p[0]) || capital(p[1]);
    return p.size() == 3 && digit(p[0]) && capital(p[1]) && capital(p[2]);
}

bool ending(std::string_view s) {
    return s == "P" || s == "M" || s == "MM" || s == "AM" || s == "QRP" || (s.size() == 1 && digit(s[0]));
}
bool country(std::string_view s) {
    return !s.empty() && s.size() <= 4 && std::any_of(s.begin(), s.end(), capital);
}
}  // namespace

std::string_view home_call(std::string_view call) {
    if (const size_t slash = call.rfind('/'); slash != call.npos && ending(call.substr(slash + 1)))
        call = call.substr(0, slash);
    if (const size_t slash = call.find('/'); slash != call.npos && country(call.substr(0, slash)))
        call = call.substr(slash + 1);
    return call;
}

bool is_callsign(std::string_view word) {
    const std::string_view home = home_call(word);
    return std::all_of(home.begin(), home.end(), [](char c) { return digit(c) || capital(c); }) &&
           plain(home);
}

std::optional<std::string> Callsigns::put(char letter, float sure) {
    if (small(letter)) letter = static_cast<char>(letter - 'a' + 'A');
    if (capital(letter) || digit(letter) || letter == '/') {
        if (word_.size() <= longest) word_ += letter;
        least_ = std::min(least_, sure);
        return {};
    }
    if (letter == '\b') {  // taken back
        if (!word_.empty()) word_.pop_back();
        return {};
    }
    if (word_.empty()) return {};
    const std::string word = std::exchange(word_, {});
    const bool after_de = std::exchange(after_de_, word == "DE");
    const float least = std::exchange(least_, 1.f);
    if (least < sure_twice || word.size() > longest || !is_callsign(word) ||
        home_call(word) == home_call(mine_))
        return {};
    if (read_.size() >= most_words) read_.clear();
    const bool twice = ++read_[word] > 1;
    return twice || (after_de && least >= sure_after_de) ? std::optional(word) : std::nullopt;
}

void Callsigns::forget() {
    word_.clear();
    after_de_ = false;
    least_ = 1;
    read_.clear();
}
}  // namespace ox::digital::text
