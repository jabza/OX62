#include "plain_english.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <sstream>

#include "callsigns.hpp"

namespace ox::morse {
namespace {
constexpr size_t longest = 400;  // characters of an answer

template <class List>
bool one_of(const std::string& w, const List& all) {
    return std::find(all.begin(), all.end(), w) != all.end();
}
bool is_call(const std::string& w) {
    const auto calls = calls_in({w});
    return !calls.empty() && calls.front().length == w.size();
}
bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

std::vector<std::string> words_of(const std::string& text) {
    std::string spaced;
    for (const char c : text) {
        if (c == ',')
            spaced += ' ';
        else if (c == '=')
            spaced += " = ";
        else
            spaced += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    std::istringstream in(spaced);
    std::vector<std::string> words;
    for (std::string w; in >> w;) {
        // "<AR>" is AR, keyed in one piece.
        if (w.size() > 2 && w.front() == '<' && w.back() == '>') w = w.substr(1, w.size() - 2);
        words.push_back(w);
    }
    return words;
}

// "579", and "5NN" or "57T", which are quicker to send.
std::string as_report(const std::string& w) {
    const auto sent_as_letter = [](char c) { return c == 'N' ? '9' : c == 'T' ? '0' : c; };
    if (w.size() < 2 || w.size() > 3 || w[0] < '1' || w[0] > '5') return "";
    std::string r = w;
    std::transform(r.begin() + 1, r.end(), r.begin() + 1, sent_as_letter);
    return std::all_of(r.begin(), r.end(), is_digit) ? r : "";
}

std::string name_of(std::string w) {
    std::transform(w.begin() + 1, w.end(), w.begin() + 1,
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return w;
}
std::string small(std::string w) {
    std::transform(w.begin(), w.end(), w.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return w;
}
}  // namespace

PlainEnglish::PlainEnglish(const std::string& file) {
    std::ifstream in(file);
    const json list = json::parse(in);
    for (const json& w : list.at("words")) {
        Entry e;
        std::istringstream words(w.at("morse").get<std::string>());
        for (std::string one; words >> one;) e.morse.push_back(one);
        e.means = w.at("means").get<std::string>();
        e.starts = w.value("starts", false);
        e.name = w.value("name", false);
        entries_.push_back(std::move(e));
    }
    std::stable_sort(entries_.begin(), entries_.end(),
                     [](const Entry& a, const Entry& b) { return a.morse.size() > b.morse.size(); });
}

const PlainEnglish::Entry* PlainEnglish::at(const std::vector<std::string>& words, size_t i) const {
    for (const Entry& e : entries_)
        if (e.morse.size() <= words.size() - i &&
            std::equal(e.morse.begin(), e.morse.end(), words.begin() + static_cast<std::ptrdiff_t>(i)))
            return &e;
    return nullptr;
}

std::vector<std::string> said_in(const std::string& message) {
    static const std::array before{"DE", "BK", "CQ", "="};
    static const std::array after{"K", "KN", "BK", "AR", "SK", "EE", "E", "+", "=", "DE", "AS"};
    std::vector<std::string> words = words_of(message);
    // "CQ CQ TEST DE DL0CALL": a call to anyone, whatever stands beside it.
    if (!words.empty() && words.front() == "CQ") return {};
    size_t from = 0, to = words.size();
    while (from < to && (is_call(words[from]) || one_of(words[from], before))) ++from;
    while (to > from && (is_call(words[to - 1]) || one_of(words[to - 1], after))) --to;
    return {words.begin() + static_cast<std::ptrdiff_t>(from),
            words.begin() + static_cast<std::ptrdiff_t>(to)};
}

std::string PlainEnglish::of(const std::string& message, const std::vector<std::string>& names) const {
    const std::vector<std::string> w = said_in(message);
    std::string out, piece_before, word_before;
    bool name = false, anew = false;  // the next is a name, or begins a new piece whatever it is
    const auto add = [&](const std::string& piece, bool starts) {
        const bool goes_on =
            piece_before.ends_with(" and") || piece_before == "and" || piece_before.ends_with("our");
        if (!out.empty()) out += (starts || anew) && !goes_on ? ", " : " ";
        out += piece;
        piece_before = piece;
        anew = false;
    };
    for (size_t i = 0; i < w.size() && out.size() < longest;) {
        if (w[i] == word_before || w[i] == "=") {  // said twice
            anew |= w[i] == "=";
            ++i;
            continue;
        }
        size_t taken = 1;
        const Entry* e = at(w, i);
        std::string means = e ? e->means : "";
        bool name_next = e && e->name;
        if (e) {
            taken = e->morse.size();
        } else if (w[i].size() > 1 && w[i].back() == '?') {  // "NAME?": a word we know, asked
            std::vector<std::string> bare{w[i].substr(0, w[i].size() - 1)};
            e = at(bare, 0);
            if (e) means = e->means + "?";
        }
        if (e) {
            if (w[i] == "UR" && taken == 1 && i + 1 < w.size() && !as_report(w[i + 1]).empty())
                means = "your report is";
            if (w[i] == "R" && taken == 1 && !anew && piece_before == "received") {
                ++i;
                continue;
            }
            add(means, e->starts);
            word_before = taken == 1 ? w[i] : "";
            name = name_next;
        } else {
            word_before = w[i];
            const bool only_letters =
                std::all_of(w[i].begin(), w[i].end(), [](char c) { return c >= 'A' && c <= 'Z'; });
            const std::string report = w[i].size() == 3 ? as_report(w[i]) : "";
            if (!report.empty())
                add(report, false);
            else if (only_letters && (name || one_of(w[i], names)))
                add(name_of(w[i]), false);
            else
                add(only_letters ? small(w[i]) : w[i], false);
            name = false;
        }
        i += taken;
    }
    if (out.size() > longest) out.resize(longest);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}
}  // namespace ox::morse
