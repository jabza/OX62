#include "running.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

#include "callsign.hpp"
#include "common/geo.hpp"

namespace ox::digital::contacts {
namespace {
constexpr double silence_s = 60;  // and what comes then is another message
constexpr size_t words_kept = 4;

bool one_of(const std::string& w, std::initializer_list<const char*> all) {
    return std::any_of(all.begin(), all.end(), [&](const char* one) { return w == one; });
}

// "589", and "5NN", which is quicker to send. Empty when it's something else.
std::string as_report(std::string w) {
    if (w.size() != 3 || w[0] < '1' || w[0] > '5') return "";
    std::replace(w.begin() + 1, w.end(), 'N', '9');
    return std::all_of(w.begin() + 1, w.end(), [](char c) { return c >= '1' && c <= '9'; }) ? w : "";
}

bool is_goodbye(const std::string& w) {
    return one_of(w, {"73", "73S", "88", "SK", "BYE"});
}

std::string as_name(const std::string& w) {
    if (w.size() < 2 || w.size() > 12) return "";
    if (!std::all_of(w.begin(), w.end(), [](char c) { return c >= 'A' && c <= 'Z'; })) return "";
    std::string name = w;
    std::transform(name.begin() + 1, name.end(), name.begin() + 1,
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name;
}

bool is_grid(const std::string& w) {
    return (w.size() == 4 || w.size() == 6) && w != "RR73" && grid_position(w).has_value();
}

// A report stands behind a word that says so, or is said twice.
std::string report_with(const std::string& w, const std::vector<std::string>& before) {
    const std::string report = as_report(w);
    if (report.empty() || before.empty()) return "";
    if (as_report(before.back()) == report) return report;
    const size_t from = before.size() > 3 ? before.size() - 3 : 0;
    const bool named =
        std::any_of(before.begin() + static_cast<std::ptrdiff_t>(from), before.end(), [](const auto& b) {
            return one_of(b, {"RST", "RSQ", "RSV", "REPORT", "RPRT", "RPT", "UR", "URS", "YOUR"});
        });
    return named ? report : "";
}

// Letters, digits and strokes make a word; a sign only at its beginning.
template <class Fn>
void each_letter(const std::string& text, std::string& word, Fn&& ended) {
    for (const char c : text) {
        const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if ((up >= 'A' && up <= 'Z') || (up >= '0' && up <= '9') || up == '/') {
            if (word.size() < 20) word += up;
        } else if (!word.empty()) {
            ended(std::exchange(word, {}));
        }
    }
}
}  // namespace

void Running::begin(const std::string& me) {
    me_ = me;
    word_.clear();
    certain_.clear();
    ended_.clear();
    next();
    ended_.clear();
}

std::vector<Spoken> Running::read(const std::string& text, const std::vector<std::string>& calls,
                                  double time) {
    if (time - heard_ > silence_s) next();
    if (ended_.size() > 100) ended_.clear();
    heard_ = time;
    certain_.insert(calls.begin(), calls.end());
    if (certain_.size() > 500) certain_ = {calls.begin(), calls.end()};
    each_letter(text, word_, [this](const std::string& w) { word(w); });
    std::vector<Spoken> all = std::exchange(ended_, {});
    all.push_back(now_);
    return all;
}

std::vector<Spoken> Running::end() {
    next();
    return std::exchange(ended_, {});
}

// Where "de" stands before this word, or 0. "de Q9XYZ Q9XYZ" may only be sure of it the second time.
size_t Running::behind_de(const std::string& w) const {
    size_t i = last_.size();
    while (i > 0 && last_[i - 1] == w) --i;
    return i > 0 && last_[i - 1] == "DE" ? i : 0;
}

// After "de". It begins a message when somebody else was speaking, or this one spoke to somebody else.
void Running::spoken_by(const std::string& call) {
    const size_t de = behind_de(call);
    const std::string to = de > 1 ? last_[de - 2] : "";
    const bool to_us = same_station(to, me_);
    if (!now_.from.empty() && (!same_station(now_.from, call) || (is_callsign(to) && to_us != now_.to_us))) {
        next();
        now_.to_us = to_us;
    }
    now_.from = call;
}

void Running::word(const std::string& w) {
    const std::string before = last_.empty() ? "" : last_.back();
    if (w == "CQ" && before != "CQ") next();
    if (behind_de(w) && is_callsign(w) && (certain_.count(w) || same_station(w, me_))) {
        spoken_by(w);
    } else if (same_station(w, me_)) {
        now_.to_us = true;
    }
    if (const std::string r = report_with(w, last_); !r.empty()) now_.report = r;
    if (is_goodbye(w)) now_.goodbye = true;
    const std::string two_before = last_.size() > 1 ? last_[last_.size() - 2] : "";
    const bool filler = one_of(before, {"IS", "HR", "HERE"});
    if (one_of(filler ? two_before : before, {"NAME", "NM", "OP"}) && now_.name.empty() &&
        !one_of(w, {"IS", "HR", "HERE", "DE", "NAME", "NM", "OP"}))
        now_.name = as_name(w);
    if (is_grid(w) &&
        (w.size() == 6 || one_of(filler ? two_before : before, {"LOC", "LOCATOR", "GRID", "SQUARE", "QRA"})))
        now_.grid = w;
    last_.push_back(w);
    if (last_.size() > words_kept) last_.erase(last_.begin());
}

void Running::next() {
    if (!word_.empty()) word(std::exchange(word_, {}));
    ended_.push_back(std::exchange(now_, {}));
    now_.number = ++number_;
    last_.clear();
}

bool says_goodbye(const std::string& text) {
    bool said = false;
    std::string word;
    each_letter(text + " ", word, [&](const std::string& w) { said |= is_goodbye(w); });
    return said;
}

std::string report_in(const std::string& text) {
    std::string report, word;
    std::vector<std::string> before;
    each_letter(text + " ", word, [&](const std::string& w) {
        if (const std::string r = report_with(w, before); !r.empty()) report = r;
        before.push_back(w);
    });
    return report;
}
}  // namespace ox::digital::contacts
