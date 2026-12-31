#include "warnings.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace ox::digital {
namespace {
constexpr double all_there_s = 60;  // after so long without a letter
constexpr size_t longest = 8000;    // letters. The longest real ones have about 3,000
constexpr double same_s = 72 * 3600, kept_s = 3 * 24 * 3600;
constexpr size_t most = 200;
constexpr const char* marks = "ZCZC";
constexpr const char* finish = "NNNN";

const char* name_of(char kind) {
    switch (kind) {
        case 'A':
        case 'L':
            return "Navigation";
        case 'B':
            return "Gale warning";
        case 'C':
            return "Ice";
        case 'D':
            return "Rescue";
        case 'E':
            return "Forecast";
        case 'F':
            return "Pilots";
        case 'G':
        case 'H':
        case 'J':
        case 'K':
            return "Navigation aids";
        default:
            return "Other";
    }
}

// Whether the last letters are this word, with one of them missing at most.
bool ends_with(const std::string& text, const std::string& word) {
    if (text.size() < word.size()) return false;
    int missing = 0;
    for (size_t i = 0; i < word.size(); ++i) {
        const char c = text[text.size() - word.size() + i];
        if (c == '_')
            ++missing;
        else if (c != word[i])
            return false;
    }
    return missing <= 1;
}

// No spaces at the ends of the lines, and no more than one empty line in a row.
std::string tidy(const std::string& text) {
    std::string out;
    for (const char c : text) {
        if (c == '\n') {
            while (out.ends_with(' ')) out.pop_back();
            if (out.empty() || out.ends_with("\n\n")) continue;
        }
        out += c;
    }
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}
}  // namespace

// ---- One message

void NavtexMessages::hear(double time, const NavtexLetter& letter) {
    waited(time);
    heard_ = time;
    // The station was lost for a moment and found again: something is missing here.
    const bool anew = std::exchange(lock_, letter.lock) != letter.lock;
    if (coming_ && anew) now_.text += '_';
    if (letter.letter == '\r') return;
    last_ += letter.letter;
    if (last_.size() > 16) last_.erase(0, 8);
    if (ends_with(last_, marks)) return begin(time);
    if (!coming_) return;
    now_.text += letter.letter;
    if (ends_with(last_, finish)) {
        now_.text.resize(now_.text.size() - std::min(now_.text.size(), std::string(finish).size()));
        now_.complete = true;
        end();
    } else if (now_.text.size() >= longest) {
        end();
    }
}

void NavtexMessages::begin(double time) {
    if (coming_) now_.text.resize(now_.text.size() - std::min<size_t>(now_.text.size(), 3));  // "ZCZ"
    end();
    coming_ = true;
    last_.clear();
    now_ = {};
    now_.time = time;
}

void NavtexMessages::waited(double time) {
    if (coming_ && time - heard_ > all_there_s) end();
}

void NavtexMessages::end() {
    last_.clear();
    if (!std::exchange(coming_, false)) return;
    read_beginning();
    now_.text = tidy(now_.text);
    got_(std::exchange(now_, {}));
}

// "EA23" and then the text. What isn't a letter or a digit in its place stays unknown.
void NavtexMessages::read_beginning() {
    std::string& t = now_.text;
    t.erase(0, std::min(t.find_first_not_of(" \n"), t.size()));
    const size_t n = std::min(t.find_first_of(" \n"), t.size());
    if (n > 5) return;  // no such thing there: all of it is text
    const std::string head = t.substr(0, n);
    t.erase(0, n);
    const auto at = [&](size_t i) { return i < head.size() ? head[i] : '_'; };
    if (std::isupper(static_cast<unsigned char>(at(0)))) now_.letter = at(0);
    if (std::isupper(static_cast<unsigned char>(at(1)))) now_.kind = at(1);
    if (std::isdigit(static_cast<unsigned char>(at(2))) && std::isdigit(static_cast<unsigned char>(at(3))))
        now_.number = (at(2) - '0') * 10 + at(3) - '0';
}

// ---- The list

bool Warnings::add(Warning w) {
    if (w.kind == 'Z') return false;  // nothing to report
    Kept k{0, std::move(w), 0, 0};
    for (const char c : k.warning.text) {
        if (c == '_')
            ++k.missing;
        else if (!std::isspace(static_cast<unsigned char>(c)))
            ++k.readable;
    }
    if (k.readable == 0 || k.readable * 3 < k.readable + k.missing) return false;

    const Warning& a = k.warning;
    const auto same = [&](const Kept& other) {
        const Warning& b = other.warning;
        const bool sure = !a.letter.empty() && a.kind != '_' && a.number >= 0;
        return sure && a.letter == b.letter && a.kind == b.kind && a.number == b.number &&
               a.time - b.time < same_s && (a.number > 0 || a.text == b.text);
    };
    const auto better = [](const Kept& x, const Kept& y) {
        return std::pair(x.warning.complete, x.readable) > std::pair(y.warning.complete, y.readable);
    };
    const auto before = std::find_if(all_.begin(), all_.end(), same);
    if (before != all_.end()) {
        if (!better(k, *before)) return false;
        all_.erase(before);
    }
    k.id = ++id_;
    all_.push_back(std::move(k));
    if (all_.size() > most) all_.pop_front();
    return true;
}

json Warnings::list(double time) const {
    json out = json::array();
    for (auto k = all_.rbegin(); k != all_.rend(); ++k) {
        const Warning& w = k->warning;
        if (time - w.time > kept_s) break;
        out.push_back({{"id", k->id},
                       {"time", w.time},
                       {"letter", w.letter.empty() ? json() : json(w.letter)},
                       {"kind", name_of(w.kind)},
                       {"number", w.number < 0 ? json() : json(w.number)},
                       {"text", w.text},
                       {"missing", k->missing},
                       {"complete", w.complete}});
    }
    return out;
}
}  // namespace ox::digital
