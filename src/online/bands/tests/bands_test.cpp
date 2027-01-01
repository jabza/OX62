// The beacons' timetable, how one is scored, the forecast in words, and what you hear.
#include <cmath>
#include <limits>

#include "../beacons.hpp"
#include "../outlook.hpp"
#include "../you.hpp"
#include "check.hpp"
#include "common/geo.hpp"

using namespace ox::online;
using namespace ox::online::bands;
using nlohmann::json;

namespace {
constexpr double hour = 1798747200;  // 2026-12-31, 20:00 UTC, when a round begins

// Against the timetable at www.ncdxf.org/beacon: in the first ten seconds of an hour 4U1UN is on 14.100, YV5B
// on 18.110, OA4B on 21.150, LU4AA on 24.930 and CS3B on 28.200.
void the_timetable() {
    const auto call = [](int band, double utc) {
        return std::string(beacons[static_cast<size_t>(beacon_on(band, utc))].call);
    };
    CHECK_EQ(call(0, hour), "4U1UN");
    CHECK_EQ(call(1, hour), "YV5B");
    CHECK_EQ(call(2, hour), "OA4B");
    CHECK_EQ(call(3, hour), "LU4AA");
    CHECK_EQ(call(4, hour), "CS3B");
    CHECK_EQ(call(0, hour + 9.99), "4U1UN");
    CHECK_EQ(call(0, hour + 10), "VE8AT");
    CHECK_EQ(call(1, hour + 10), "4U1UN");
    CHECK_EQ(call(0, hour + 179), "YV5B");
    CHECK_EQ(call(0, hour + 180), "4U1UN");
    for (int b = 0; b < beacon_count; ++b) {
        int on = 0;
        for (double t = hour; t < hour + 180; t += 10) {
            const int band = beacon_band_of(b, t);
            on += band >= 0;
            if (band >= 0) CHECK_EQ(beacon_on(band, t), b);
        }
        CHECK_EQ(on, beacon_band_count);
        CHECK(ox::grid_position(beacons[static_cast<size_t>(b)].grid).has_value());
    }
    CHECK_EQ(beacon_band_at(14'100'000), 0);
    CHECK_EQ(beacon_band_at(28'200'400), 4);
    CHECK_EQ(beacon_band_at(14'200'000), -1);

    // All in turn: a whole round on each, so that every beacon is heard once.
    CHECK_EQ(band_to_hear(-1, -1, hour), static_cast<int>(static_cast<int64_t>(hour / 180) % 5));
    CHECK_EQ(band_to_hear(-1, -1, hour), band_to_hear(-1, -1, hour + 179));
    CHECK_EQ((band_to_hear(-1, -1, hour) + 1) % 5, band_to_hear(-1, -1, hour + 180));
    CHECK_EQ(band_to_hear(3, -1, hour), 3);
    // Followed: where it is, and between its turns as before.
    CHECK_EQ(band_to_hear(3, 0, hour), 0);
    CHECK_EQ(band_to_hear(3, 0, hour + 40), 4);
    CHECK_EQ(band_to_hear(3, 0, hour + 50), 3);
}

// Ten readings a second for a turn: noise around -110 dBm, and the beacon for its first part.
void turn(Scores& s, double from, int band, double over_noise, double first_s = 0, double last_s = 9.95) {
    for (double t = first_s; t < last_s; t += 0.1) {
        const double noise = -110 + 2 * std::sin(t * 37) + std::sin(t * 101);
        s.sample(from + t, band, static_cast<float>(t < 5 ? std::max(noise, -110 + over_noise) : noise));
    }
}

void a_beacon_is_scored() {
    Scores s;
    CHECK_EQ(s.of(0, 0).when, 0);
    // Three empty turns tell what the noise is, then one with a beacon.
    for (int i = 0; i < 3; ++i) turn(s, hour + 10 * i, 0, 0);
    turn(s, hour + 30, 0, 30);
    CHECK_EQ(s.of(3, 0).when, 0);  // not before the turn is over
    turn(s, hour + 40, 0, 0);
    CHECK_EQ(s.of(3, 0).when, hour + 30);
    CHECK(s.of(3, 0).heard);
    CHECK(s.of(3, 0).snr_db >= 24 && s.of(3, 0).snr_db <= 31);
    CHECK(!s.of(1, 0).heard);
    CHECK_EQ(s.of(1, 0).when, hour + 10);

    // A crackle isn't one.
    Scores c;
    for (int i = 0; i < 4; ++i) turn(c, hour + 10 * i, 0, 0);
    for (double t = 0; t < 10; t += 0.1) c.sample(hour + 40 + t, 0, t > 3 && t < 3.25 ? -60 : -110);
    turn(c, hour + 50, 0, 0);
    CHECK(!c.of(4, 0).heard);

    // And a strong one counts also when it's the first thing that is heard.
    Scores first;
    turn(first, hour, 1, 40);
    turn(first, hour + 10, 1, 0);
    CHECK(first.of(beacon_on(1, hour), 1).heard);
}

void what_doesnt_count() {
    // Tuned away in the middle, or too late.
    Scores s;
    turn(s, hour, 0, 30, 0, 6);
    s.retuned(hour + 6);
    turn(s, hour, 1, 30, 6);
    turn(s, hour + 10, 1, 0);
    CHECK_EQ(s.of(beacon_on(0, hour), 0).when, 0);
    CHECK_EQ(s.of(beacon_on(1, hour), 1).when, 0);
    // Turned right at the beginning, as Hear beacons does it.
    Scores ours;
    ours.sample(hour + 9.9, 0, -110);
    ours.retuned(hour + 10.1);
    turn(ours, hour + 10, 1, 30, 0.2);
    turn(ours, hour + 20, 1, 0);
    CHECK(ours.of(beacon_on(1, hour + 10), 1).heard);
    // Hardly anything was measured.
    Scores few;
    turn(few, hour, 0, 30, 9.4);
    turn(few, hour + 10, 0, 0);
    CHECK_EQ(few.of(0, 0).when, 0);
    // On no band of theirs, and nonsense from the meter.
    Scores odd;
    turn(odd, hour, -1, 30);
    for (double t = 0; t < 10; t += 0.1)
        odd.sample(hour + 10 + t, 0, std::numeric_limits<float>::quiet_NaN());
    turn(odd, hour + 20, 0, 0);
    CHECK_EQ(odd.of(1, 0).when, 0);
}

void kept_scores() {
    Scores s;
    turn(s, hour, 0, 30);
    turn(s, hour + 10, 0, 0);
    Scores again;
    again.take_kept(json::parse(s.kept().dump()));
    CHECK(again.of(0, 0).heard);
    CHECK_EQ(again.of(0, 0).when, hour);
    for (const json& bad : {json(), json(5), json::array({1, 2}), json(std::vector<int>(90, 1)),
                            json(std::vector<json>(90, json{1, 2, 3}))}) {
        Scores b;
        b.take_kept(bad);
        CHECK(!b.of(0, 0).heard);
    }
    CHECK_EQ(weakest_power_w(40), 0.1);
    CHECK_EQ(weakest_power_w(27), 1);
    CHECK_EQ(weakest_power_w(17), 10);
    CHECK_EQ(weakest_power_w(7), 100);
}

// ---- The forecast

const ox::Position london{51.52, -0.13};

Signals all_of(float db) {
    return Signals(beacons.size(),
                   std::vector<std::vector<float>>(24, std::vector<float>(outlook_bands().size(), db)));
}

void the_outlook() {
    CHECK_EQ(outlook_circuits(london).size(), beacons.size());
    for (const Circuit& c : outlook_circuits(london))
        CHECK(c.mhz.size() == outlook_bands().size() && c.mhz.size() <= 11);

    // 5 watts are 23 dB less than the 1,000 that it's worked out for, and -12 dB is needed.
    const auto word = [](float db, double watts) {
        return outlook(all_of(db), london, watts, 2026, 12).at("20m");
    };
    CHECK_EQ(word(12, 5).day, "good");
    CHECK_EQ(word(10, 5).day, "poor");
    CHECK_EQ(word(10, 10).day, "good");
    CHECK_EQ(word(10, 5).near_night, "poor");
    CHECK_EQ(word(20, 0).day, "poor");
    CHECK_EQ(word(std::numeric_limits<float>::quiet_NaN(), 5).day, "poor");
    CHECK(!outlook(all_of(50), london, 5, 2026, 12).contains("160m"));
    CHECK(!outlook(all_of(50), london, 5, 2026, 12).contains("6m"));

    // Two of 18 are fair, three are good. Finland, Madeira and Tel Aviv are near London.
    Signals s = all_of(-50);
    const auto open = [&](size_t beacon) {
        for (auto& h : s[beacon]) h[4] = 50;  // 20m
    };
    open(0);
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").day, "poor");
    open(1);
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").day, "fair");
    open(2);
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").day, "good");
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").near_day, "poor");
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("15m").day, "poor");
    open(13);
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").near_day, "fair");
    open(14);
    CHECK_EQ(outlook(s, london, 5, 2026, 12).at("20m").near_day, "good");

    // By day only: in December the sun is up in London from 8 to 16.
    Signals day = all_of(-50);
    for (auto& beacon : day)
        for (size_t h = 7; h < 15; ++h) beacon[h][4] = 50;  // VOACAP's 08:00 to 15:00
    CHECK_EQ(outlook(day, london, 5, 2026, 12).at("20m").day, "good");
    CHECK_EQ(outlook(day, london, 5, 2026, 12).at("20m").night, "poor");

    // Where the sun doesn't rise, nothing can be said about the day.
    const Words north = outlook(all_of(50), {78, 15}, 5, 2026, 12).at("20m");
    CHECK_EQ(north.day, "none");
    CHECK_EQ(north.night, "good");
    // On a beacon's own doorstep there are still enough near ones.
    CHECK_EQ(outlook(all_of(50), *ox::grid_position("KP20dh"), 5, 2026, 12).at("20m").near_day, "good");
}

// ---- You

json row(const std::string& call, const std::string& band, double last, double km,
         const std::string& source = "digital") {
    return {{"call", call}, {"band", band},     {"last", last}, {"km", km},  {"lat", km / 100},
            {"lon", 5},     {"source", source}, {"name", ""},   {"note", ""}};
}

void you_hear() {
    You you;
    json named = row("1Q4ABC", "20m", hour, 9000);
    named["name"] = "Karl";
    you.add({row("1Q0ABC", "20m", hour - 10, 700), row("1Q1ABC", "20m", hour - 20, 1200),
             row("1Q0ABC", "20m", hour - 5, 700, "morse"), row("1Q2ABC", "40m", hour - 30, 300),
             row("1Q3ABC", "20m", hour - 4000, 5000), row("1Q5ABC", "20m", hour, 8000, "you"), named, 5,
             json::object()},
            hour - 3600);
    CHECK_EQ(you.bands().size(), 2u);
    const HeardHere& h = you.bands().at("20m");
    CHECK_EQ(h.calls.size(), 2u);
    CHECK_EQ(*h.farthest_km, 1200);
    CHECK_EQ(h.last, hour - 5);
    CHECK_EQ(h.places.size(), 2u);
    json nowhere = row("1Q9ABC", "10m", hour, 0);
    nowhere["km"] = nowhere["lat"] = nowhere["lon"] = nullptr;
    you.add(json::array({nowhere}), hour - 3600);
    CHECK(!you.bands().at("10m").farthest_km);
    you.add("no list", 0);
}
}  // namespace

int main() {
    the_timetable();
    a_beacon_is_scored();
    what_doesnt_count();
    kept_scores();
    the_outlook();
    you_hear();
    return checks_failed();
}
