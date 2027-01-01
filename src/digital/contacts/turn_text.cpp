#include "turn_text.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <sstream>

#include "callsign.hpp"

namespace ox::digital::contacts {
namespace {
constexpr const char* unknown = "...";

std::vector<std::string> words_of(const std::string& text) {
    std::vector<std::string> words;
    std::istringstream in(text.substr(0, 60));
    for (std::string w; in >> w;) words.push_back(w);
    return words;
}

bool all(const std::string& w, char from, char to) {
    return std::all_of(w.begin(), w.end(), [=](char c) { return c >= from && c <= to; });
}

bool is_grid(const std::string& w) {
    return w.size() == 4 && all(w.substr(0, 2), 'A', 'R') && all(w.substr(2), '0', '9') && w != "RR73";
}

// "-07" and "+12".
std::optional<int> report_in(const std::string& w) {
    if (w.size() < 2 || w.size() > 3 || (w[0] != '+' && w[0] != '-')) return {};
    if (!all(w.substr(1), '0', '9')) return {};
    return std::stoi(w);
}

// The callsign in "Q9XYZ" or "<Q9XYZ>", "..." for "<...>", or nothing.
std::string call_in(std::string w) {
    if (w.size() > 2 && w.front() == '<' && w.back() == '>') w = w.substr(1, w.size() - 2);
    return w == unknown || is_callsign(w) ? w : "";
}

// After CQ: up to four letters, or the last three digits of a frequency.
bool is_only_to(const std::string& w) {
    return (w.size() <= 4 && all(w, 'A', 'Z')) || (w.size() == 3 && all(w, '0', '9'));
}

Said a_cq(const std::vector<std::string>& w) {
    Said s;
    size_t at = 1;
    if (w.size() > 2 && is_only_to(w[1])) s.only_to = w[at++];
    if (at >= w.size()) return s;
    const std::string from = call_in(w[at]);
    if (from.empty() || from == unknown) return s;
    s.what = Says::cq;
    s.from = from;
    if (at + 1 < w.size() && is_grid(w[at + 1])) s.grid = w[at + 1];
    return s;
}

void read_last(Said& s, const std::string& w) {
    if (const auto db = report_in(w)) {
        s.what = Says::report;
        s.db = *db;
    } else if (const auto r = report_in(w.substr(0, 1) == "R" ? w.substr(1) : "")) {
        s.what = Says::r_report;
        s.db = *r;
    } else if (w == "RR73" || w == "RRR") {
        s.what = Says::confirmation;
    } else if (w == "73") {
        s.what = Says::goodbye;
    } else if (is_grid(w)) {
        s.grid = w;
    }
}

// "Q7DEF RR73; Q9XYZ <PJ4/Q0ABC> -08"
std::vector<Said> two_at_once(const std::vector<std::string>& w) {
    Said first, second;
    first.what = Says::confirmation;
    second.what = Says::report;
    first.to = call_in(w[0]);
    second.to = call_in(w[2]);
    second.from = call_in(w[3]);
    const auto db = report_in(w[4]);
    if (first.to.empty() || second.to.empty() || second.from.empty() || second.from == unknown || !db)
        return {{}};
    second.db = *db;
    first.from = second.from;
    return {first, second};
}
}  // namespace

std::vector<Said> said(const std::string& text) {
    const std::vector<std::string> w = words_of(text);
    if (w.size() < 2 || w.back() == "?") return {{}};
    if (w[0] == "CQ") return {a_cq(w)};
    if (w.size() == 5 && w[1] == "RR73;") return two_at_once(w);
    Said s;
    s.to = call_in(w[0]);
    s.from = call_in(w[1]);
    if (s.to.empty() || s.from.empty() || s.from == unknown) return {{}};
    s.what = Says::call;
    if (w.size() > 2) read_last(s, w.back());
    return {s};
}

std::string report_text(int db) {
    char text[8];
    std::snprintf(text, sizeof text, "%+03d", std::clamp(db, -30, 49));
    return text;
}

std::string cq(const std::string& me, const std::string& grid) {
    const bool room = usual_form(me) && !grid.empty();
    return "CQ " + me + (room ? " " + grid.substr(0, 4) : "");
}

std::string to_them(const std::string& them, const std::string& me, const std::string& last) {
    const auto code = [](const std::string& call) { return "<" + call + ">"; };
    const bool report = report_in(last) || report_in(last.empty() ? "" : last.substr(1));
    // /P and /R are written in one place that both callsigns share.
    const bool both_endings =
        (them.ends_with("/P") && me.ends_with("/R")) || (them.ends_with("/R") && me.ends_with("/P"));
    std::string to = usual_form(them) && !both_endings ? them : code(them), from = me, end = last;
    if (!usual_form(me)) {
        if (report) {
            from = code(me);
        } else {
            to = code(them);
            if (is_grid(last)) end.clear();
        }
    }
    return to + " " + from + (end.empty() ? "" : " " + end);
}
}  // namespace ox::digital::contacts
