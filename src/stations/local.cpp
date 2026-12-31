// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/local_stations.c: names no author

// From OpenX6X00's src/local_stations.c. It is a model for an ordinary aerial, not a measurement.
#include "local.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace ox::stations {
namespace {
constexpr float least = 40;  // dBuV/m: about the weakest that can be heard
constexpr double km_per_degree = 111.2;

struct Point {
    float x = 0, y = 0;  // km from the middle of the place, to the east and to the north
};

struct Transmitter {
    int64_t hz = 0;
    Point at;
    float power = 0, height = 0;  // dB over 1 kW and over 1 m
    bool directed = false;
    std::array<float, 12> loss{};  // dB, from north on each 30 degrees
    char hours = 0;
    Position position;
    std::string name;

    float field(const Point& p) const;            // dBuV/m
    float field_all_round(const Point& p) const;  // the most it can be: an aerial only takes away
};

float Transmitter::field_all_round(const Point& p) const {
    const float km = std::max(std::hypot(at.x - p.x, at.y - p.y), 1.0f);
    if (hz >= 30'000'000) {
        const float far = 20 * std::log10(km);
        return power + std::min(106.9f - far, 74.8f + height - 2 * far - 0.13f * km);
    }
    // Along the ground, by day.
    const float mhz = static_cast<float>(hz) / 1e6f, q = 0.582f * km * mhz * mhz / 5;
    const float ground = (2 + 0.3f * q) / (2 + q + 0.6f * q * q);
    return power + 109.5f + 20 * std::log10(ground / km) - 0.09f * std::cbrt(mhz) * std::max(km - 80, 0.0f);
}

float Transmitter::field(const Point& p) const {
    const float db = field_all_round(p);
    if (!directed) return db;
    const float turn = std::atan2(p.x - at.x, p.y - at.y) / static_cast<float>(M_PI) * 6 + 12;
    const auto i = static_cast<size_t>(turn);
    const float part = turn - static_cast<float>(i);
    return db - loss[i % 12] * (1 - part) - loss[(i + 1) % 12] * part;
}

Transmitter read(const Query& q, const Position& place) {
    Transmitter t;
    t.hz = q.number(0);
    t.position = {static_cast<double>(q.number(1)) / 1e4, static_cast<double>(q.number(2)) / 1e4};
    const double east = std::remainder(t.position.lon - place.lon, 360);
    t.at.x =
        static_cast<float>(east * km_per_degree * std::cos((t.position.lat + place.lat) / 2 * M_PI / 180));
    t.at.y = static_cast<float>((t.position.lat - place.lat) * km_per_degree);
    t.power = 10 * std::log10(static_cast<float>(q.number(3)) / 1000);
    t.height = 20 * std::log10(std::max(q.empty(4) ? 60.0f : static_cast<float>(q.number(4)), 20.0f));
    const std::string aerial = q.text(5);
    if (aerial.size() == t.loss.size()) {
        t.directed = true;
        for (size_t i = 0; i < t.loss.size(); ++i) t.loss[i] = 2 * static_cast<float>(aerial[i] - 'A');
    } else if (aerial.size() == 1) {
        t.hours = aerial[0];
    }
    return t;
}

// Who is heard on one frequency: the station that is the strongest at the most points. Its transmitters count
// as one.
LocalStation strongest(const std::vector<Transmitter>& all, const std::vector<Point>& points) {
    std::map<std::string, std::pair<int, float>> won;
    for (const Point& p : points) {
        const Transmitter* best = nullptr;
        float top = least;
        for (const auto& t : all)
            if (const float db = t.field(p); db >= top) top = db, best = &t;
        if (!best) continue;
        won[best->name].first++;
        won[best->name].second += top;
    }
    if (won.empty()) return {};
    const auto winner = std::max_element(won.begin(), won.end(),
                                         [](const auto& a, const auto& b) { return a.second < b.second; });
    LocalStation s;
    for (const Point& p : points) {
        float top = -1000;
        for (const auto& t : all) {
            if (t.name != winner->first) continue;
            if (s.name.empty()) s = {t.hz, t.name, 0, t.hours, t.position};
            top = std::max(top, t.field(p));
        }
        s.field += top / static_cast<float>(points.size());
    }
    return s;
}

void add_channel(std::vector<Transmitter>& all, const std::vector<Point>& points,
                 std::vector<LocalStation>& out) {
    while (!all.empty()) {
        const LocalStation s = strongest(all, points);
        if (s.name.empty()) return;
        out.push_back(s);
        if (!s.hours) return;
        std::erase_if(
            all, [](const Transmitter& t) { return t.hours != 0; });  // who is heard while that one is off
    }
}
}  // namespace

int LocalStation::bars() const {
    const std::array<float, 3> limits =
        fm() ? std::array<float, 3>{50, 60, 74} : std::array<float, 3>{54, 66, 80};
    return 1 +
           static_cast<int>(std::count_if(limits.begin(), limits.end(), [&](float l) { return field >= l; }));
}

std::vector<LocalStation> local_stations(const Database& db, const Position& place, bool whole_square) {
    std::vector<Point> points{{}};
    const float w = static_cast<float>(2 * km_per_degree * std::cos(place.lat * M_PI / 180)),
                h = km_per_degree;
    if (whole_square) {
        points.clear();
        for (int i = 0; i < 100; ++i)
            points.push_back({((static_cast<float>(i % 10) + 0.5f) / 10 - 0.5f) * w,
                              ((static_cast<float>(i / 10) + 0.5f) / 10 - 0.5f) * h});
    }
    // Nothing is heard from further than 9 degrees: 1000 km.
    Query q(db,
            "SELECT hz, lat, lon, watts, height, aerial, name FROM local WHERE lat BETWEEN ? AND ? ORDER BY "
            "hz, name");
    q.bind(1, static_cast<int64_t>((place.lat - 9) * 1e4))
        .bind(2, static_cast<int64_t>((place.lat + 9) * 1e4));
    std::vector<LocalStation> out;
    std::vector<Transmitter> channel;
    while (q.next()) {
        Transmitter t = read(q, place);
        Point nearest;
        if (whole_square) nearest = {std::clamp(t.at.x, -w / 2, w / 2), std::clamp(t.at.y, -h / 2, h / 2)};
        if (t.field_all_round(nearest) < least) continue;
        t.name = q.text(6);
        if (!channel.empty() && channel[0].hz != t.hz) {
            add_channel(channel, points, out);
            channel.clear();
        }
        channel.push_back(std::move(t));
    }
    add_channel(channel, points, out);
    return out;
}
}  // namespace ox::stations
