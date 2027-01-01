#include "waiting.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

#include "../hostile.hpp"
#include "common/geo.hpp"

namespace ox::online::psk {
namespace {
constexpr double again_s = 300, same_band_s = 3600;
constexpr size_t most_waiting = 1000, most_seen = 20'000;

const std::set<std::string> modes{"FT8", "FT4", "JS8", "WSPR"};

std::string key(const Heard& h) {
    return h.call + " " + h.band;
}
}  // namespace

void Waiting::add(const json& rows, double since) {
    if (!rows.is_array()) return;
    for (const json& row : rows) {
        const auto id = number_of(row, "id"), last = number_of(row, "last"), hz = number_of(row, "hz");
        if (!id || !last || *last <= since || text_of(row, "source", 10) != "digital") continue;
        if (const auto seen = seen_.find(std::llround(*id)); seen != seen_.end() && seen->second >= *last)
            continue;
        seen_[std::llround(*id)] = *last;
        Heard h{text_of(row, "call", 12),
                text_of(row, "grid", 6),
                text_of(row, "band", 8),
                hz ? std::llround(*hz) : 0,
                0,
                text_of(row, "mode", 8),
                *last};
        // "-14 dB". An S meter's "S7" says nothing to them.
        const std::string strength = text_of(row, "strength", 10);
        char* end = nullptr;
        h.snr_db = static_cast<int>(std::strtol(strength.c_str(), &end, 10));
        if (!is_callsign(h.call) || h.hz <= 0 || h.hz > UINT32_MAX || !modes.contains(h.mode) ||
            end == strength.c_str())
            continue;
        if (!grid_position(h.grid)) h.grid.clear();
        waiting_[key(h)] = h;
    }
    while (waiting_.size() > most_waiting)
        waiting_.erase(std::min_element(waiting_.begin(), waiting_.end(), [](const auto& a, const auto& b) {
            return a.second.time < b.second.time;
        }));
    if (seen_.size() > most_seen) std::erase_if(seen_, [&](const auto& s) { return s.second <= since; });
}

std::vector<Heard> Waiting::due(double now) const {
    const auto was_told = [&](const std::string& what, double in_s) {
        const auto it = told_.find(what);
        return it != told_.end() && it->second > now - in_s;
    };
    std::map<std::string, const Heard*> newest;  // one for each callsign
    for (const auto& [name, h] : waiting_) {
        if (was_told(h.call, again_s) || was_told(name, same_band_s)) continue;
        const Heard*& n = newest[h.call];
        if (!n || n->time < h.time) n = &h;
    }
    std::vector<Heard> all;
    for (const auto& [call, h] : newest) all.push_back(*h);
    std::stable_sort(all.begin(), all.end(), [](const Heard& a, const Heard& b) { return a.time > b.time; });
    return all;
}

void Waiting::told(const std::vector<Heard>& some, double now) {
    for (const Heard& h : some) told_[h.call] = told_[key(h)] = now;
    std::erase_if(told_, [&](const auto& t) { return t.second < now - same_band_s; });
    // Also those that are heard again on a band they've been told about: it's no news until the hour is over,
    // and by then they're heard afresh, or gone.
    std::erase_if(waiting_, [&](const auto& w) { return told_.contains(w.first); });
}

int Waiting::told_since(double time) const {
    return static_cast<int>(std::count_if(told_.begin(), told_.end(), [&](const auto& t) {
        return t.second > time && t.first.find(' ') == std::string::npos;
    }));
}

json Waiting::kept() const {
    json seen = json::array();
    for (const auto& [id, last] : seen_) seen.push_back({id, last});
    return {{"told", told_}, {"seen", seen}};
}

void Waiting::take_kept(const json& kept) try {
    told_ = kept.at("told").get<std::map<std::string, double>>();
    for (const json& s : kept.at("seen")) seen_[s.at(0)] = s.at(1);
} catch (const json::exception&) {  // of another version
}
}  // namespace ox::online::psk
