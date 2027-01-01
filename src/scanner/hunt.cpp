#include "hunt.hpp"

#include <algorithm>

namespace ox::scanner {
namespace {
constexpr Ms half = 500;
constexpr Ms compared = 5000;  // with how it was this long ago
constexpr Ms part = 2000;      // the mean of two seconds each, as noise is never still
constexpr double difference_db = 2;
}  // namespace

void Hunt::reading(Ms now, double dbm) {
    if (halves_.empty() || now - halves_.back().at >= half) halves_.push_back({now, 0, 0});
    halves_.back().sum += dbm;
    ++halves_.back().count;
    while (now - halves_.front().at > line_ms) halves_.pop_front();
    compare(now);
}

void Hunt::moved() {
    halves_.clear();
    loudest_.reset();
    loudest_yet_ = false;
    trend_ = Trend::unknown;
}

std::optional<double> Hunt::mean(Ms from, Ms to) const {
    double sum = 0;
    int count = 0;
    for (const Half& h : halves_)
        if (h.at > from && h.at <= to) sum += h.dbm(), ++count;
    return count ? std::optional(sum / count) : std::nullopt;
}

void Hunt::compare(Ms now) {
    const auto here = mean(now - part, now), before = mean(now - compared - part, now - compared);
    if (!here) return;
    loudest_yet_ = before && (!loudest_ || *here >= *loudest_);
    loudest_ = std::max(loudest_.value_or(*here), *here);
    if (!before) return;
    const double more = *here - *before;
    trend_ = more >= difference_db ? Trend::louder : more <= -difference_db ? Trend::quieter : Trend::same;
}

std::optional<double> Hunt::now() const {
    if (halves_.empty()) return {};
    return mean(halves_.back().at - part, halves_.back().at);
}

bool Hunt::mark(Ms now) {
    const auto dbm = this->now();
    if (!dbm || marks_.size() >= most_marks) return false;
    marks_.push_back({static_cast<int>(marks_.size()) + 1, now, *dbm});
    return true;
}

int Hunt::loudest_mark() const {
    const auto m = std::max_element(marks_.begin(), marks_.end(),
                                    [](const Mark& a, const Mark& b) { return a.dbm < b.dbm; });
    return m == marks_.end() ? 0 : m->n;
}

std::vector<double> Hunt::line(Ms now) const {
    std::vector<double> out;
    for (const Half& h : halves_)
        if (now - h.at <= line_ms) out.push_back(h.dbm());
    return out;
}

std::string Hunt::words() const {
    const std::string where =
        loudest_mark() ? " It was loudest at mark " + std::to_string(loudest_mark()) + "." : "";
    switch (trend_) {
        case Trend::louder:
            return loudest_yet_ ? "Louder: you're getting closer. This is the loudest so far."
                                : "Louder: you're getting closer.";
        case Trend::quieter:
            return "Quieter." + where;
        case Trend::same:
            return "About the same.";
        case Trend::unknown:
            break;
    }
    return "Walk slowly, and stop now and then for five seconds.";
}
}  // namespace ox::scanner
