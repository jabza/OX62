#include "names.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <tuple>

#include "common/bands.hpp"

namespace ox::stations {
namespace {
// In the order in which they count.
constexpr std::array kind_order{"memory",   "local",    "volmet", "broadcast", "special", "utility",
                                "aircraft", "activity", "birdie", "digital",   "calling", "band"};

size_t rank(const std::string& kind) {
    return static_cast<size_t>(std::find(kind_order.begin(), kind_order.end(), kind) - kind_order.begin());
}

int64_t memory_reach(const std::string& mode) {
    if (mode == "cw" || mode == "cw-r") return 100;
    if (mode == "am" || mode == "sam") return 2000;
    if (mode == "fm") return 5000;
    return mode == "wfm" ? 50'000 : 500;
}

const Memory* memory_at(int64_t hz, const Sources& s) {
    const Memory* best = nullptr;
    for (const Memory& m : s.memories) {
        const int64_t off = std::abs(m.hz - hz);
        if (off > memory_reach(m.mode)) continue;
        if (!best || std::pair(off, -m.id) < std::pair(std::abs(best->hz - hz), -best->id)) best = &m;
    }
    return best;
}

const LocalStation* local_at(int64_t hz, const Sources& s) {
    const LocalStation* best = nullptr;
    const int64_t reach = hz >= 30'000'000 ? 50'000 : 2000;
    auto it = std::lower_bound(s.local.begin(), s.local.end(), hz - reach,
                               [](const LocalStation& l, int64_t from) { return l.hz < from; });
    for (; it != s.local.end() && it->hz <= hz + reach; ++it)
        if ((!best || std::abs(it->hz - hz) < std::abs(best->hz - hz)) && it->on(s.now.now())) best = &*it;
    return best;
}

// Weather broadcasts take turns on a frequency: how many minutes ago this one's turn began.
int since_turn(const std::string& slots, int minute) {
    int since = 60;
    for (size_t i = 0; i + 1 < slots.size(); i += 3)
        since = std::min(since, (minute - std::atoi(slots.c_str() + i) + 60) % 60);
    return since;
}

// Several stations share many frequencies. The one whose times are known comes first, then the nearest
// frequency, the one whose turn it is, the one meant for listeners nearest to here, the nearest sender, and
// the shortest programme: a guest on a station that is on all day.
const Line* line_at(int64_t hz, bool behind, const Sources& s, const Kinds& kinds) {
    const Line* best = nullptr;
    std::tuple<bool, int64_t, int, double, double, int> least;
    for (const Line& l : s.timetable.between(hz - 2000, hz + 2000)) {
        const int64_t off = std::abs(l.hz - hz);
        if (!l.on || l.behind != behind || off > (l.mode == "am" ? 2000 : 1000)) continue;
        if (!kinds.empty() && !kinds.contains(l.kind)) continue;
        const std::tuple key(!l.sure, off, since_turn(l.slots, s.now.minute() % 60), l.km_to, l.km_from,
                             l.hours.minutes());
        if (!best || key < least) best = &l, least = key;
    }
    return best;
}

Name name_of(const Line& l, const Timetable& t) {
    const Entry& s = t.stations()[static_cast<size_t>(l.station)];
    Name n{s.name, l.kind, t.language(l.language), l.mode, l.hz};
    if (!l.target.empty()) n.detail += (n.detail.empty() ? "To " : ", to ") + t.place(l.target);
    if (l.special >= 0 && n.detail.empty()) n.detail = t.country(s.itu).name;
    return n;
}

// Of several, those of the own part of the world come first.
std::optional<Name> aircraft_at(int64_t hz, const Sources& s, const Kinds& kinds) {
    std::optional<Name> far;
    for (const Family& f : s.timetable.families()) {
        const char* kind = f.kind == "volmet" ? "volmet" : "aircraft";
        const auto it = std::lower_bound(f.hz.begin(), f.hz.end(), hz - 1000);
        if (it == f.hz.end() || *it > hz + 1000 || (!kinds.empty() && !kinds.contains(kind))) continue;
        const Name n{f.name, kind, f.area, "usb", *it};
        if (f.areas.find(s.aircraft_area) != std::string::npos) return n;
        if (!far) far = n;
    }
    return far;
}

const Spot* spot_at(int64_t hz, const Sources& s) {
    const Spot* best = nullptr;
    for (const Spot& x : s.spots) {
        const int64_t off = std::abs(x.hz - hz);
        // Many share the dial of a digital mode, so none of them is the one you hear there.
        if (x.mode == "digital" || off > (x.mode == "cw" ? 200 : 1000)) continue;
        if (!best || std::pair(off, -x.time) < std::pair(std::abs(best->hz - hz), -best->time)) best = &x;
    }
    return best;
}

const Mark* mark_at(int64_t hz, const Sources& s, const Kinds& kinds) {
    const Mark* best = nullptr;
    for (const Mark& m : s.timetable.marks()) {
        const int64_t off = std::abs(m.hz - hz);
        if (off > 500 || m.regions.find(static_cast<char>('0' + s.region)) == std::string::npos) continue;
        if (!kinds.empty() && !kinds.contains(m.kind == "digital" ? "digital" : "calling")) continue;
        if (!best || off < std::abs(best->hz - hz)) best = &m;
    }
    return best;
}

std::optional<Name> known_at(int64_t hz, const Sources& s, const Kinds& kinds) {
    const auto wants = [&](const char* kind) { return kinds.empty() || kinds.contains(kind); };
    if (wants("memory"))
        if (const Memory* m = memory_at(hz, s)) return Name{m->name, "memory", "", m->mode, m->hz};
    const LocalStation* near = wants("local") ? local_at(hz, s) : nullptr;
    const Name local = near ? Name{near->name, "local", "", near->fm() ? "wfm" : "am", near->hz} : Name{};
    // A weak local station on AM only counts when nobody else is on the frequency.
    if (near && (near->fm() || near->bars() >= 2)) return local;
    if (const Line* l = line_at(hz, false, s, kinds)) return name_of(*l, s.timetable);
    if (near) return local;
    if (const Line* l = line_at(hz, true, s, kinds)) return name_of(*l, s.timetable);
    if (auto n = aircraft_at(hz, s, kinds)) return n;
    if (wants("activity"))
        if (const Spot* x = spot_at(hz, s)) return Name{x->call, "activity", x->place, x->mode, x->hz};
    if (wants("birdie"))
        for (int64_t b : s.birdies)
            if (std::abs(b - hz) <= 150) return Name{"Birdie", "birdie", "", "", b};
    if (const Mark* m = mark_at(hz, s, kinds))
        return Name{m->name, m->kind == "digital" ? "digital" : "calling", "", mark_mode(*m, s.region),
                    m->hz};
    return {};
}

std::vector<int64_t> listed_between(int64_t from, int64_t to, const Sources& s) {
    std::vector<int64_t> all;
    const auto add = [&](int64_t hz) {
        if (hz >= from && hz <= to) all.push_back(hz);
    };
    for (const auto& m : s.memories) add(m.hz);
    for (const auto& l : s.local) add(l.hz);
    for (const auto& l : s.timetable.between(from, to))
        if (l.on) add(l.hz);
    for (const auto& f : s.timetable.families())
        for (int64_t hz : f.hz) add(hz);
    for (const auto& x : s.spots) add(x.hz);
    for (int64_t hz : s.birdies) add(hz);
    for (const auto& m : s.timetable.marks()) add(m.hz);
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    return all;
}
}  // namespace

std::string band_title(int64_t hz, int region) {
    const Band* band = band_at(hz, region);
    if (!band) return "";
    if (band->kind == Use::fm_radio) return "FM";
    std::string title = band->name;  // "20m", "medium_wave"
    std::replace(title.begin(), title.end(), '_', ' ');
    if (title[0] >= 'a') title[0] = static_cast<char>(title[0] - 'a' + 'A');
    return title;
}

Name name_at(int64_t hz, const Sources& from, const Kinds& kinds) {
    if (auto n = known_at(hz, from, kinds)) return *n;
    return {band_title(hz, from.region), "band", "", "", hz};
}

std::vector<Name> names_between(int64_t from_hz, int64_t to_hz, const Sources& from, const Kinds& kinds,
                                size_t max) {
    std::vector<Name> out;
    for (int64_t hz : listed_between(from_hz, to_hz, from)) {
        auto n = known_at(hz, from, kinds);
        // When a more important one a little beside it wins, that one is written, where it is.
        if (n && n->hz == hz) out.push_back(std::move(*n));
    }
    if (out.size() <= max) return out;
    std::stable_sort(out.begin(), out.end(),
                     [](const Name& a, const Name& b) { return rank(a.kind) < rank(b.kind); });
    out.resize(max);
    std::sort(out.begin(), out.end(), [](const Name& a, const Name& b) { return a.hz < b.hz; });
    return out;
}
}  // namespace ox::stations
