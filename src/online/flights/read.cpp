// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00, under the LGPL 2.1 or later: see read.hpp.
#include "read.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "../hostile.hpp"

namespace ox::online::flights {
namespace {
constexpr double too_old_s = 60;   // it's some 15 km further by then
constexpr double rounding_km = 8;  // at most, when a place is rounded to a tenth of a degree both ways
constexpr double km_in_a_mile = 1.852;
constexpr int widest = 250;  // sea miles, the most that the site answers
constexpr size_t most_shown = 200;
constexpr double low_feet = 10'000, near_km = 30;  // heard on airband without much of an antenna

double radians(double degrees) {
    return degrees * std::numbers::pi / 180;
}

// Degrees from north, along the shortest way.
int bearing(const Position& from, const Position& to) {
    const double a = radians(from.lat), b = radians(to.lat), east = radians(to.lon - from.lon);
    const double y = std::sin(east) * std::cos(b);
    const double x = std::cos(a) * std::sin(b) - std::sin(a) * std::cos(b) * std::cos(east);
    return (static_cast<int>(std::lround(std::atan2(y, x) * 180 / std::numbers::pi)) + 360) % 360;
}

double to_a_tenth(double degrees) {
    return std::round(degrees * 10) / 10 + 0.0;  // never "-0.0"
}

std::optional<int> whole(const json& from, const char* field, double least, double most) {
    const auto n = number_of(from, field);
    if (!n || *n < least || *n > most) return {};
    return static_cast<int>(std::lround(*n));
}

// The first of two that is there: what its instruments say, or what follows from its satellite position.
std::optional<int> either(const json& from, const char* one, const char* other, double least, double most) {
    const auto n = whole(from, one, least, most);
    return n ? n : whole(from, other, least, most);
}

std::optional<Aircraft> one(const json& a) {
    const auto lat = number_of(a, "lat"), lon = number_of(a, "lon");
    if (!lat || !lon || std::abs(*lat) > 90 || std::abs(*lon) > 180) return {};
    if (number_of(a, "seen_pos").value_or(0) > too_old_s) return {};
    Aircraft c;
    c.id = text_of(a, "hex", 8);
    std::transform(c.id.begin(), c.id.end(), c.id.begin(),
                   [](char l) { return l >= 'a' && l <= 'z' ? static_cast<char>(l - 32) : l; });
    if (c.id.starts_with("~")) c.id.erase(0, 1);  // not one of its own, but worked out by the receivers
    c.call = text_of(a, "flight", 8);
    c.reg = text_of(a, "r", 10);
    c.type = text_of(a, "t", 4);
    c.name = text_of(a, "desc", 40);
    c.at = {*lat, *lon};
    c.on_ground = text_of(a, "alt_baro", 8) == "ground";
    if (!c.on_ground) c.feet = either(a, "alt_baro", "alt_geom", -2000, 100'000);
    c.knots = whole(a, "gs", 0, 3000);
    c.track = either(a, "track", "true_heading", 0, 360);
    if (c.track) *c.track %= 360;
    c.feet_a_minute = either(a, "baro_rate", "geom_rate", -50'000, 50'000);
    c.squawk = text_of(a, "squawk", 4);
    const std::string emergency = text_of(a, "emergency", 16);
    c.emergency = (!emergency.empty() && emergency != "none") || c.squawk == "7500" || c.squawk == "7600" ||
                  c.squawk == "7700";
    return c;
}

json or_null(const std::optional<int>& n) {
    return n ? json(*n) : json();
}
}  // namespace

std::optional<std::vector<Aircraft>> read_aircraft(const std::string& body) {
    const auto all = read_json(body);
    if (!all || !all->is_object()) return {};
    const auto list = all->find("ac");
    // With nobody in the sky the list can be missing.
    if (list == all->end() ? !all->contains("total") : !list->is_array()) return {};
    std::vector<Aircraft> found;
    for (const json& a : list_of(*all, "ac"))
        if (auto c = one(a)) found.push_back(std::move(*c));
    return found;
}

json around(const std::vector<Aircraft>& all, const Position& you, double km) {
    std::vector<std::pair<double, const Aircraft*>> near;
    for (const Aircraft& a : all)
        if (const double away = km_between(you, a.at); away <= km) near.emplace_back(away, &a);
    std::stable_sort(near.begin(), near.end(),
                     [](const auto& x, const auto& y) { return x.first < y.first; });
    if (near.size() > most_shown) near.resize(most_shown);
    json rows = json::array();
    for (const auto& [away, a] : near)
        rows.push_back(
            {{"id", a->id},
             {"call", a->call},
             {"reg", a->reg},
             {"type", a->type},
             {"name", a->name},
             {"lat", a->at.lat},
             {"lon", a->at.lon},
             {"km", std::round(away * 10) / 10},
             {"bearing", bearing(you, a->at)},
             {"feet", or_null(a->feet)},
             {"on_ground", a->on_ground},
             {"knots", or_null(a->knots)},
             {"track", or_null(a->track)},
             {"feet_a_minute", or_null(a->feet_a_minute)},
             {"squawk", a->squawk},
             {"emergency", a->emergency},
             {"low_and_near", away <= near_km && (a->on_ground || (a->feet && *a->feet < low_feet))}});
    return rows;
}

std::string question_for(const Position& you, double km) {
    char path[64];
    const int miles = std::min(widest, static_cast<int>(std::ceil((km + rounding_km) / km_in_a_mile)));
    std::snprintf(path, sizeof path, "/v2/point/%.1f/%.1f/%d", to_a_tenth(you.lat), to_a_tenth(you.lon),
                  miles);
    return path;
}
}  // namespace ox::online::flights
