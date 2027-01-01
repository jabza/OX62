#include "transcript.hpp"

#include <algorithm>
#include <utility>

namespace ox::morse {
namespace {
constexpr int64_t pause_s = 4;
constexpr size_t longest_line = 400;
constexpr size_t box_holds = 300;  // the one on the screen has room for half as many
}  // namespace

void Transcript::theirs(const std::vector<Line>& lines) {
    // A letter that the reader wasn't sure of can turn out to be none, and its line with it.
    for (size_t i = lines_.size(); i-- > box_;) {
        const Line& l = lines_[i].line;
        const bool there =
            std::any_of(lines.begin(), lines.end(), [&](const Line& n) { return n.number == l.number; });
        if (!lines_[i].yours && !there) settle(i);
    }
    for (const Line& l : lines) {
        const auto known = std::find_if(lines_.begin() + static_cast<std::ptrdiff_t>(box_), lines_.end(),
                                        [&](const Said& s) { return !s.yours && s.line.number == l.number; });
        if (known != lines_.end()) {
            known->line = l;
            continue;
        }
        if (l.text.empty()) continue;
        // The reader is some seconds behind, so you may have begun to answer already.
        auto at = lines_.end();
        while (at != lines_.begin() + static_cast<std::ptrdiff_t>(box_) && at[-1].yours &&
               at[-1].line.time > l.time)
            --at;
        lines_.insert(at, {l, false});
    }
    make_room();
}

// Only what is sure stays.
void Transcript::settle(size_t at) {
    Line& l = lines_[at].line;
    if (l.text.size() == l.sure) return;
    l.text.resize(std::min(l.sure, l.text.size()));
    while (!l.text.empty() && l.text.back() == ' ') l.text.pop_back();
    l.sure = l.text.size();
    if (l.text.empty()) lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(at));
}

void Transcript::ours(const std::string& letters, int64_t time) {
    const bool on = ours_goes_on_ && !lines_.empty() && lines_.back().yours && time - ours_time_ < pause_s &&
                    lines_.back().line.text.size() < longest_line;
    ours_time_ = time;
    if (letters == " ") {  // none at the end of a line
        word_ended_ = on;
        return;
    }
    if (!on) {
        lines_.push_back({Line{}, true});
        lines_.back().line.time = time;
        ours_goes_on_ = true;
    }
    Line& l = lines_.back().line;
    if (std::exchange(word_ended_, false) && on) l.text += ' ';
    l.text += letters;
    l.sure = l.text.size();
    l.calls = calls_in({l.text});
    make_room();
}

void Transcript::begin_box() {
    for (size_t i = lines_.size(); i-- > box_;)
        if (!lines_[i].yours) settle(i);
    box_ = lines_.size();
    ours_goes_on_ = false;
}

void Transcript::clear() {
    lines_.clear();
    box_ = 0;
    ours_goes_on_ = false;
}

void Transcript::make_room() {
    size_t sum = 0, first = lines_.size();
    while (first > 0 && sum + lines_[first - 1].line.text.size() <= most)
        sum += lines_[--first].line.text.size();
    lines_.erase(lines_.begin(), lines_.begin() + static_cast<std::ptrdiff_t>(first));
    box_ -= std::min(box_, first);
}

json Transcript::box() const {
    size_t sum = 0, first = lines_.size();
    while (first > box_ && sum < box_holds) sum += lines_[--first].line.text.size();
    return lines_from(first);
}

std::vector<Transcript::HeardCall> Transcript::calls_since(int64_t time) const {
    std::vector<HeardCall> all;
    for (const auto& [l, yours] : lines_) {
        if (yours || l.time < time) continue;
        for (const Call& c : l.calls) {
            if (!c.certain) continue;
            const std::string call = l.text.substr(c.start, c.length);
            auto known =
                std::find_if(all.begin(), all.end(), [&](const HeardCall& h) { return h.call == call; });
            if (known == all.end()) known = all.insert(known, {call, 0, 0});
            known->time = l.time;
            ++known->times;
        }
    }
    return all;
}

json Transcript::lines_from(size_t first) const {
    json all = json::array();
    for (size_t i = first; i < lines_.size(); ++i) {
        const auto& [l, yours] = lines_[i];
        json calls = json::array();
        for (const Call& c : l.calls) calls.push_back({c.start, c.length});
        all.push_back({{"time", l.time},
                       {"yours", yours},
                       {"text", l.text},
                       {"sure", l.sure},
                       {"calls", std::move(calls)}});
    }
    return all;
}
}  // namespace ox::morse
