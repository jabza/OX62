#include "page.hpp"

#include <algorithm>
#include <cstdio>

#include "english.hpp"

namespace ox::digital::text {
namespace {
constexpr size_t most = 16'000, most_lines = 1000;
constexpr size_t long_line = 400;  // it goes on in another one at the next space
constexpr double pause_s = 6;      // after this somebody else is there, more often than not

bool in_a_word(char c) {
    return small(c) || capital(c) || digit(c) || c == '/';
}
char big(char c) {
    return small(c) ? static_cast<char>(c - 'a' + 'A') : c;
}

// "-- 14.070 MHz --", and more digits where they are needed.
std::string place(int64_t hz) {
    char text[40];
    std::snprintf(text, sizeof text, "%.6f", static_cast<double>(hz) / 1e6);
    std::string number = text;
    while (number.back() == '0' && number.size() - number.find('.') > 4) number.pop_back();
    return "-- " + number + " MHz --";
}
}  // namespace

void Page::read(double time, const std::string& text) {
    write(time, text, false);
}
void Page::sent(double time, const std::string& text) {
    write(time, text, true);
}

void Page::write(double time, const std::string& text, bool yours) {
    if (time - newest_ > pause_s) open_ = false;
    newest_ = time;
    for (const char c : text) put(time, c, yours);
    while (size_ > most || lines_.size() > most_lines) {
        size_ -= lines_.front().text.size();
        lines_.pop_front();
    }
}

void Page::put(double time, char c, bool yours) {
    if (open_ && lines_.back().yours != yours) open_ = false;
    if (c == '\n' || c == '\r') return end_line();
    if (c == '\b') {
        if (!open_ || lines_.back().text.empty()) return;
        std::string& text = lines_.back().text;
        text.pop_back();
        --size_;
        std::erase_if(lines_.back().calls, [&](const auto& p) { return p.first + p.second > text.size(); });
        return;
    }
    if (c < ' ' || c > '~') return;
    if (open_ && c == ' ' && lines_.back().text.size() >= long_line) return end_line();
    if (!open_) {
        if (c == ' ') return;
        lines_.push_back({time, "", yours, 0, {}});
        open_ = true;
    }
    lines_.back().text += c;
    ++size_;
}

void Page::found(const std::string& call) {
    if (call.empty()) return;
    for (auto l = lines_.rbegin(); l != lines_.rend() && !l->hz; ++l) {
        if (l->yours) continue;
        std::string text = l->text;
        std::transform(text.begin(), text.end(), text.begin(), big);
        for (size_t at = 0; (at = text.find(call, at)) != text.npos; at += call.size()) {
            const size_t end = at + call.size();
            if ((at && in_a_word(text[at - 1])) || (end < text.size() && in_a_word(text[end]))) continue;
            const std::pair here(at, call.size());
            const auto after = std::lower_bound(l->calls.begin(), l->calls.end(), here);
            if (after == l->calls.end() || *after != here) l->calls.insert(after, here);
        }
    }
}

void Page::moved(double time, int64_t hz) {
    open_ = false;
    if (lines_.empty()) return;
    // Turned on through a band: only where it stops.
    if (lines_.back().hz) {
        size_ -= lines_.back().text.size();
        lines_.pop_back();
        if (lines_.empty()) return;
    }
    lines_.push_back({time, place(hz), false, hz, {}});
    size_ += lines_.back().text.size();
}

json Page::lines() const {
    json all = json::array();
    for (const Line& l : lines_) {
        json line{
            {"time", l.time}, {"text", l.text}, {"yours", l.yours}, {"calls", l.calls}, {"hz", nullptr}};
        if (l.hz) line["hz"] = l.hz;
        all.push_back(std::move(line));
    }
    return all;
}
}  // namespace ox::digital::text
