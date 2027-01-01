#include "verdict.hpp"

#include <algorithm>
#include <cmath>

namespace ox::antenna {
using json = nlohmann::json;

namespace {
constexpr double flat = 0.05;
constexpr size_t at_the_edge = 2;  // readings
constexpr size_t most_readings = 1000;

double rounded(double x) {
    return std::round(x * 100) / 100;
}

// Where a straight line from one reading to the next crosses into Good.
int64_t crossing(const Point& a, double at_a, const Point& b, double at_b) {
    const double part = (good_up_to - at_a) / (at_b - at_a);
    return a.hz + std::llround(part * static_cast<double>(b.hz - a.hz));
}

template <class T>
json or_null(const std::optional<T>& x) {
    return x ? json(*x) : json();
}
}  // namespace

std::vector<std::optional<double>> line(const Sweep& s) {
    const auto& all = s.readings;
    std::vector<std::optional<double>> drawn(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        if (!all[i].reading) continue;
        double sum = *all[i].reading;
        int n = 1;
        for (const size_t k : {i - 1, i + 1})
            if (s.smooth && k < all.size() && all[k].reading) sum += *all[k].reading, ++n;
        drawn[i] = rounded(sum / n);
    }
    return drawn;
}

Verdict judge(const Sweep& s) {
    const auto drawn = line(s);
    const auto& all = s.readings;
    size_t low = all.size();
    for (size_t i = 0; i < all.size(); ++i)
        if (drawn[i] && (low == all.size() || *drawn[i] < *drawn[low])) low = i;
    Verdict v;
    if (low == all.size()) return v;

    const auto within = [&](size_t i, double limit) {
        return i < all.size() && drawn[i] && *drawn[i] <= limit;
    };
    size_t from = low, to = low;
    while (within(from - 1, *drawn[low] + flat)) --from;
    while (within(to + 1, *drawn[low] + flat)) ++to;
    v.best_hz = (all[from].hz + all[to].hz) / 2;
    const size_t middle = (from + to) / 2;
    const double best = *drawn[low];
    v.best_word = best <= good_up_to ? "good" : best <= fair_up_to ? "fair" : "poor";

    if (best <= good_up_to) {
        from = to = low;
        while (within(from - 1, good_up_to)) --from;
        while (within(to + 1, good_up_to)) ++to;
        const bool line_goes_on_left = from > 0 && drawn[from - 1];
        const bool line_goes_on_right = to + 1 < all.size() && drawn[to + 1];
        v.good_from_hz = line_goes_on_left
                             ? crossing(all[from], *drawn[from], all[from - 1], *drawn[from - 1])
                             : all[from].hz;
        v.good_to_hz =
            line_goes_on_right ? crossing(all[to], *drawn[to], all[to + 1], *drawn[to + 1]) : all[to].hz;
    }

    const bool good = v.best_word == "good";
    if (best >= no_match_from)
        v.advice = "no_match";
    else if (!good && s.whole && middle < at_the_edge)
        v.advice = "too_long";
    else if (!good && s.whole && middle + at_the_edge >= all.size())
        v.advice = "too_short";
    else if (v.best_word == "poor")
        v.advice = "poor";
    else if (!good)
        v.advice = "usable";
    else
        v.advice = from == 0 && to + 1 == all.size() ? "good_all" : "good_part";
    return v;
}

// ---- As JSON

json kept_as(const Sweep& s) {
    json readings = json::array();
    for (const Point& p : s.readings) readings.push_back({p.hz, or_null(p.reading)});
    return {{"swept", s.swept},
            {"watts", s.watts},
            {"whole", s.whole},
            {"smooth", s.smooth},
            {"readings", readings}};
}

std::optional<Sweep> kept_from(const json& j) {
    try {
        Sweep s{j.at("swept"), j.at("watts"), j.at("whole"), j.at("smooth"), {}};
        for (const json& p : j.at("readings")) {
            Point one{p.at(0), {}};
            if (!p.at(1).is_null()) one.reading = p.at(1).get<double>();
            if (!s.readings.empty() && one.hz <= s.readings.back().hz) return {};
            s.readings.push_back(one);
        }
        if (s.readings.empty() || s.readings.size() > most_readings) return {};
        return s;
    } catch (const json::exception&) {
        return {};
    }
}

json shown_as(const Sweep& s) {
    const Verdict v = judge(s);
    const auto drawn = line(s);
    json readings = json::array();
    for (size_t i = 0; i < drawn.size(); ++i)
        readings.push_back({{"hz", s.readings[i].hz},
                            {"reading", or_null(s.readings[i].reading)},
                            {"line", or_null(drawn[i])}});
    return {{"swept", s.swept},
            {"watts", s.watts},
            {"whole", s.whole},
            {"readings", readings},
            {"best_hz", or_null(v.best_hz)},
            {"best_word", v.best_word},
            {"good_from_hz", or_null(v.good_from_hz)},
            {"good_to_hz", or_null(v.good_to_hz)},
            {"advice", v.advice}};
}
}  // namespace ox::antenna
