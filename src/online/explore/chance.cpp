#include "chance.hpp"

#include <algorithm>
#include <cmath>

namespace ox::online::explore {
namespace {
constexpr size_t most_at_once = 11;  // VOACAP's frequencies for one way
constexpr double lowest_hz = 2e6, highest_hz = 30e6;
constexpr double a_bar_db = 10;

// How far over the noise it has to be for one bar.
double needs_db(const std::string& mode) {
    if (mode == "am" || mode == "sam") return 10;
    if (mode == "cw") return -8;
    return mode == "usb-d" || mode == "lsb-d" ? -15 : 5;
}

bool on_shortwave(int64_t hz) {
    const auto f = static_cast<double>(hz);
    return f >= lowest_hz && f <= highest_hz;
}

double mhz(int64_t hz) {
    return std::round(static_cast<double>(hz) / 1e4) / 100;  // the cards have room for two decimals
}

using Table = std::map<std::tuple<double, double, double>, float>;  // place and MHz: dB

// Of several places it may come from, two have to be heard: of the twelve for hams that is about as many as
// make a band "good" in Bands.
std::optional<double> signal(const Idea& i, int64_t hz, const Table& table) {
    std::vector<double> all;
    for (const Position& p : i.from) {
        const auto it = table.find({p.lat, p.lon, mhz(hz)});
        if (it != table.end() && std::isfinite(it->second)) all.push_back(it->second);
    }
    if (all.empty()) return {};
    std::sort(all.rbegin(), all.rend());
    return all[std::min<size_t>(1, all.size() - 1)] + 10 * std::log10(i.kilowatts);
}
}  // namespace

std::vector<Circuit> ways(const Ideas& ideas, const Position& home) {
    std::map<std::pair<double, double>, std::vector<double>> wanted;
    for (const Idea& i : ideas)
        for (const Position& p : i.from)
            for (const int64_t hz : i.choices)
                if (on_shortwave(hz)) wanted[{p.lat, p.lon}].push_back(mhz(hz));
    std::vector<Circuit> all;
    for (auto& [from, f] : wanted) {
        std::sort(f.begin(), f.end());
        f.erase(std::unique(f.begin(), f.end()), f.end());
        for (size_t at = 0; at < f.size(); at += most_at_once) {
            const auto begin = f.begin() + static_cast<long>(at);
            const auto end = f.begin() + static_cast<long>(std::min(at + most_at_once, f.size()));
            all.push_back({{from.first, from.second}, home, {begin, end}});
        }
    }
    return all;
}

Ideas with_bars(Ideas ideas, const std::vector<Circuit>& ways, const Signals& signals) {
    Table table;
    for (size_t w = 0; w < ways.size(); ++w)
        for (size_t f = 0; f < ways[w].mhz.size(); ++f)
            table[{ways[w].from.lat, ways[w].from.lon, ways[w].mhz[f]}] = signals[w][0][f];
    Ideas all;
    for (Idea& i : ideas) {
        if (i.bars) {
            all.push_back(std::move(i));
            continue;
        }
        double best = -1;
        for (const int64_t hz : i.choices) {
            const auto db = signal(i, hz, table);
            const double bars = db ? std::floor((*db - needs_db(i.mode)) / a_bar_db) + 1 : 0;
            if (bars > best) best = bars, i.hz = hz;
        }
        i.bars = static_cast<int>(std::clamp(best, 0.0, 4.0));
        if (i.bars) all.push_back(std::move(i));
    }
    return all;
}

Ideas without_bars(Ideas ideas) {
    for (Idea& i : ideas) i.hz = i.choices.at(0), i.bars = 0;
    return ideas;
}

void add_heard(Ideas& ideas, const std::vector<int64_t>& heard_hz) {
    constexpr int64_t near_hz = 3000;
    for (Idea& i : ideas) {
        const bool heard = std::any_of(heard_hz.begin(), heard_hz.end(),
                                       [&](int64_t hz) { return std::abs(hz - i.hz) <= near_hz; });
        if (heard && i.bars) i.bars = std::min(4, i.bars + 1);
    }
}
}  // namespace ox::online::explore
