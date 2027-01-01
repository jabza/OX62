#include "cb_look.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace ox::scanner {
namespace {
constexpr int64_t beside = 4000;        // a voice on FM or AM reaches this far from its channel
constexpr int64_t seen_from = 185'000;  // how far from the middle a channel can be
constexpr size_t ends = 4;              // the slopes of the filter are in it, which costs a few dB there
constexpr double shows_db = 10;         // over the quiet ones, and somebody may be there
}  // namespace

void CbLook::start(const std::vector<Place>& channels) {
    channels_.clear();
    places_.clear();
    for (const Place& c : channels) channels_.push_back(c.hz);
    bars_.assign(channels_.size(), {});
    std::vector<int64_t> left = channels_;
    std::sort(left.begin(), left.end());
    for (size_t i = 0; i < left.size();) {
        // Halfway between two channels, because of the receiver's own spike in the middle.
        const int64_t middle = left[i] + seen_from - 10'000;
        places_.push_back(middle);
        while (i < left.size() && left[i] <= middle + seen_from) ++i;
    }
}

void CbLook::picture(Ms now, const Line& l) {
    for (size_t i = 0; i < channels_.size(); ++i) {
        const auto hz = static_cast<double>(channels_[i]);
        const auto dbm = strongest(l, hz - beside, hz + beside, ends);
        if (!dbm) continue;
        // One picture is mostly chance, so what was there a moment ago still counts.
        Bar& b = bars_[i];
        const bool goes_on = b.dbm && now - b.seen < 500;
        b.dbm = goes_on ? *b.dbm + 0.4 * (*dbm - *b.dbm) : *dbm;
        b.seen = now;
    }
}

std::optional<double> CbLook::quiet() const {
    std::vector<double> all;
    for (const Bar& b : bars_)
        if (b.dbm) all.push_back(*b.dbm);
    if (all.empty()) return {};
    const auto quarter = all.begin() + static_cast<std::ptrdiff_t>(all.size() / 4);
    std::nth_element(all.begin(), quarter, all.end());
    return *quarter;
}

std::vector<size_t> CbLook::busy() const {
    std::vector<size_t> out;
    const auto least = quiet();
    for (size_t i = 0; least && i < bars_.size(); ++i)
        if (bars_[i].dbm && *bars_[i].dbm >= *least + shows_db) out.push_back(i);
    std::stable_sort(out.begin(), out.end(),
                     [&](size_t a, size_t b) { return *bars_[a].dbm > *bars_[b].dbm; });
    return out;
}

std::vector<size_t> CbLook::quietest(size_t how_many) const {
    std::vector<size_t> all(bars_.size());
    std::iota(all.begin(), all.end(), 0);
    std::stable_sort(all.begin(), all.end(),
                     [&](size_t a, size_t b) { return bars_[a].dbm.value_or(0) < bars_[b].dbm.value_or(0); });
    all.resize(std::min(all.size(), how_many));
    return all;
}
}  // namespace ox::scanner
