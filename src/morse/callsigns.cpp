// The shape of a callsign as in OpenX6X00 (LGPL-2.1-or-later): src/cw_parse.c.
#include "callsigns.hpp"

#include <algorithm>
#include <map>
#include <numeric>

namespace ox::morse {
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
    if (p.size() == 1) return letter(p[0]);
    if (p.size() == 2) return letter(p[0]) || letter(p[1]);
    return p.size() == 3 && digit(p[0]) && letter(p[1]) && letter(p[2]);
}

bool ending(std::string_view s) {
    return s == "P" || s == "M" || s == "MM" || s == "AM" || s == "QRP" || (s.size() == 1 && digit(s[0]));
}

bool callsign(std::string_view s) {
    if (const size_t slash = s.rfind('/'); slash != s.npos && ending(s.substr(slash + 1)))
        s = s.substr(0, slash);
    // "F/N0CALL": a visitor.
    if (const size_t slash = s.find('/'); slash != s.npos) {
        const std::string_view country = s.substr(0, slash);
        if (country.empty() || country.size() > 4 || std::none_of(country.begin(), country.end(), letter))
            return false;
        s = s.substr(slash + 1);
    }
    return std::none_of(s.begin(), s.end(), [](char c) { return !digit(c) && !letter(c); }) && plain(s);
}

struct Word {
    std::string_view text;
    size_t start;
    bool sure;
};
std::vector<Word> words_of(const Heard& heard) {
    std::vector<Word> words;
    for (size_t at = 0; at < heard.text.size();) {
        const size_t end = std::min(heard.text.find(' ', at), heard.text.size());
        if (end > at) {
            const auto likely = heard.likely.empty() ? heard.likely : heard.likely.subspan(at, end - at);
            words.push_back({heard.text.substr(at, end - at), at,
                             std::accumulate(likely.begin(), likely.end(), 0.f) >= sure_enough});
        }
        at = end + 1;
    }
    return words;
}

// b is a, read badly: one letter wrong, missing or too many, or the end is missing.
bool nearly(std::string_view a, std::string_view b) {
    if (a.starts_with(b)) return true;
    if (a.size() > b.size()) std::swap(a, b);
    if (b.size() - a.size() > 1) return false;
    const auto [in_a, in_b] = std::mismatch(a.begin(), a.end(), b.begin());
    return std::equal(in_a + (a.size() == b.size()), a.end(), in_b + 1, b.end());
}
}  // namespace

std::vector<Call> calls_in(const Heard& heard) {
    std::vector<Call> calls;
    std::string_view before;
    for (const Word& w : words_of(heard)) {
        if (callsign(w.text)) calls.push_back({w.start, w.text.size(), w.sure && before == "DE"});
        before = w.text;
    }
    return calls;
}

std::optional<Sender> sender_in(std::span<const Heard> heard, bool ended) {
    constexpr int between = 4;  // so many words can stand between CQ and the callsign: "CQ CQ TEST DX"
    std::vector<std::vector<Word>> lines;
    std::map<std::string_view, int> times;
    for (const Heard& h : heard)
        for (const Word& w : lines.emplace_back(words_of(h)))
            if (callsign(w.text)) ++times[w.text];

    std::optional<Sender> last;
    const auto take = [&](const Word& w, Sender::How how, size_t line) {
        // "CQ DE DL0CALL DE DL0CALL": the same call.
        if (last && last->line == line && last->call == w.text && last->how == Sender::How::cq) how = last->how;
        if (times[w.text] > 1) {
            last = {std::string(w.text), true, how, line};
            return;
        }
        const auto twice = std::find_if(times.begin(), times.end(),
                                        [&](const auto& t) { return t.second > 1 && nearly(t.first, w.text); });
        if (twice != times.end())
            last = {std::string(twice->first), true, how, line};
        else if (w.sure)
            last = {std::string(w.text), false, how, line};
    };
    for (size_t n = 0; n < lines.size(); ++n) {
        const auto& words = lines[n];
        const auto is_call = [&](size_t i) { return i < words.size() && callsign(words[i].text); };
        bool alone = !words.empty(), cq = false;
        const auto said = [&](size_t i, Sender::How how) {
            // "CQ DL0CALL DE N0CALL": that one is called.
            if (!is_call(i) || (i + 1 < words.size() && words[i + 1].text == "DE")) return;
            take(words[i], how, n);
            cq = false;  // the next one in this line answers them
        };
        int since_cq = between + 1;
        for (size_t i = 0; i < words.size(); ++i) {
            const bool your_turn = i > 0 && i + 1 == words.size() && words[i].text == "K";
            alone &= your_turn || (is_call(i) && words[i].text == words[0].text);
            if (words[i].text == "TEST" && i > 0 && is_call(i - 1)) {
                said(i - 1, Sender::How::cq);  // "TU DL0CALL TEST" ends with it, and callers come next
                since_cq = between + 1;
            } else if (words[i].text == "CQ" || words[i].text == "TEST") {
                cq = true;
                since_cq = 0;
            } else if (words[i].text == "DE") {
                said(i + 1, cq ? Sender::How::cq : Sender::How::de);
                since_cq = between + 1;
            } else if (is_call(i)) {
                if (since_cq <= between) said(i, Sender::How::cq);
                since_cq = between + 1;
            } else {
                ++since_cq;
            }
        }
        if (alone) said(0, Sender::How::alone);
        // "DL0CALL DL0CALL" can still become "DL0CALL DL0CALL 5NN": then they were called.
        if (alone && !ended && n + 1 == lines.size() && last && last->line == n) last->certain = false;
    }
    return last;
}
}  // namespace ox::morse
