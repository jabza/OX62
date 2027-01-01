// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/swrscan_window.c, the two lists: Copyright (c) 2026 Giovanni Ricciardi IU1WXY, own code of the IU1WXY
//   firmware

#include "places.hpp"

#include <algorithm>
#include <array>

namespace ox::antenna {
namespace {
// Both ends belong to them. The beacons on the air all over the world, the WSPR frequencies and the beacon
// parts of 10 m and 6 m.
constexpr Range quiet[] = {{14'099'000, 14'101'000}, {18'109'000, 18'111'000}, {21'149'000, 21'151'000},
                           {24'929'000, 24'931'000}, {28'199'000, 28'201'000}, {1'838'000, 1'838'300},
                           {3'570'000, 3'570'300},   {5'366'100, 5'366'400},   {7'040'000, 7'040'300},
                           {10'140'100, 10'140'400}, {14'097'000, 14'097'300}, {18'106'000, 18'106'300},
                           {21'096'000, 21'096'300}, {24'926'000, 24'926'300}, {28'126'000, 28'126'300},
                           {50'294'400, 50'294'700}, {28'190'000, 28'225'000}, {50'400'000, 50'500'000}};

// Also with TX allowed on Anywhere. Distress and safety at sea (Radio Regulations, Appendix 15, and all of
// the guard band of 2182 kHz), search and rescue (3023 and 5680 kHz), time signals (5.53 to 5.56) and radio
// astronomy.
constexpr Range safety[] = {
    {2'173'500, 2'190'500},   {4'122'000, 4'128'000},   {4'174'500, 4'180'500},   {4'204'500, 4'210'500},
    {6'212'000, 6'218'000},   {6'265'000, 6'271'000},   {6'309'000, 6'315'000},   {8'288'000, 8'294'000},
    {8'373'500, 8'379'500},   {8'411'500, 8'417'500},   {12'287'000, 12'293'000}, {12'517'000, 12'523'000},
    {12'574'000, 12'580'000}, {16'417'000, 16'423'000}, {16'692'000, 16'698'000}, {16'801'500, 16'807'500},
    {3'020'000, 3'026'000},   {5'677'000, 5'683'000},   {2'495'000, 2'505'000},   {4'995'000, 5'005'000},
    {9'995'000, 10'005'000},  {14'990'000, 15'010'000}, {19'990'000, 20'010'000}, {24'990'000, 25'010'000},
    {13'360'000, 13'410'000}, {25'550'000, 25'670'000}};

constexpr std::array all_eleven{"160m", "80m", "60m", "40m", "30m", "20m", "17m", "15m", "12m", "10m", "6m"};
constexpr std::array choice{500'000, 200'000, 100'000, 50'000, 20'000};
constexpr int widest_elsewhere = 500'000;
// What the radio itself can send on.
constexpr Range radio{100'000, 55'000'000};
// An edge belongs to the band, but the radio's own frequency can be off by this much and more.
constexpr int64_t inside_the_edge = 500;

bool in(int64_t hz, const Range& r) {
    return hz >= r.from_hz && hz <= r.to_hz;
}

// Where the band plan for this part of the world begins and ends, and for what it leaves out the worldwide
// list.
Range edges(const Band& band, int region) {
    Range edges{band.to_hz, band.from_hz};
    const auto add = [&](int64_t from, int64_t to) {
        if (from >= band.to_hz || to <= band.from_hz) return;
        edges = {std::min(edges.from_hz, from), std::max(edges.to_hz, to)};
    };
    for (const Part& p : ham_plan(region)) add(p.from_hz, p.to_hz);
    if (edges.from_hz > edges.to_hz)
        for (const Range& r : ham_ranges()) add(r.from_hz, r.to_hz);
    return edges;
}

// A part of it around hz, moved inwards at an edge.
Range part_of(const Range& all, int64_t hz, int64_t width) {
    if (!width || width >= all.to_hz - all.from_hz) return all;
    const int64_t from = std::clamp(hz - width / 2, all.from_hz, all.to_hz - width);
    return {from, from + width};
}
}  // namespace

bool steps_over(int64_t hz) {
    const auto here = [hz](const Range& r) { return in(hz, r); };
    return std::ranges::any_of(quiet, here) || std::ranges::any_of(safety, here);
}

bool Allowed::operator==(const Allowed& other) const {
    const auto same = [](const Range& a, const Range& b) {
        return a.from_hz == b.from_hz && a.to_hz == b.to_hz;
    };
    return region == other.region && anywhere == other.anywhere &&
           std::ranges::equal(transverters, other.transverters, same);
}

bool on_transverter(int64_t hz, const Allowed& allowed) {
    return std::ranges::any_of(allowed.transverters, [hz](const Range& r) { return in(hz, r); });
}

std::optional<Stretch> around(int64_t hz, int width_hz, const Allowed& allowed) {
    if (!in(hz, radio)) return {};
    const Band* band = band_at(hz, allowed.region);
    if (band && band->kind == Use::phone) {
        const Range all = edges(*band, allowed.region), part = part_of(all, hz, width_hz);
        const bool whole = part.from_hz == all.from_hz && part.to_hz == all.to_hz;
        return Stretch{band->name, part.from_hz, part.to_hz, whole, whole ? 0 : width_hz};
    }
    if (!allowed.anywhere) return {};
    const Range part = part_of(radio, hz, width_hz ? std::min(width_hz, widest_elsewhere) : widest_elsewhere);
    return Stretch{elsewhere, part.from_hz, part.to_hz, false, width_hz == widest_elsewhere ? 0 : width_hz};
}

std::vector<int> widths(int64_t hz, const Allowed& allowed) {
    std::vector<int> list;
    const auto all = around(hz, 0, allowed);
    for (const int w : choice)
        if (all && w < all->to_hz - all->from_hz) list.push_back(w);
    return list;
}

std::vector<Stretch> all_bands(const Allowed& allowed) {
    std::vector<Stretch> list;
    for (const Band& b : bands(allowed.region)) {
        if (b.kind != Use::phone || std::ranges::find(all_eleven, b.name) == all_eleven.end()) continue;
        const Range all = edges(b, allowed.region);
        list.push_back({b.name, all.from_hz, all.to_hz, true, 0});
    }
    return list;
}

std::vector<int64_t> points(const Stretch& s, int count, const Allowed& allowed) {
    std::vector<int64_t> list;
    const int64_t from = s.from_hz + inside_the_edge, to = s.to_hz - inside_the_edge;
    for (int i = 0; i < count; ++i) {
        const int64_t hz = from + (to - from) * i / (count - 1);
        // Both are looked at again here, so that no mistake above this line can put a signal out of bounds.
        const bool may = in(hz, radio) && (allowed.anywhere || in_ham_band(hz));
        if (may && !steps_over(hz) && !on_transverter(hz, allowed)) list.push_back(hz);
    }
    return list;
}
}  // namespace ox::antenna
