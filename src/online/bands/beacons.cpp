// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/beacons.c: names no author

// The beacons, their timetable (https://www.ncdxf.org/beacon) and the rules for what counts as heard are
// OpenX6X00's. 4U1UN starts the hour on 14.100; ten seconds later it goes up to 18.110, and the next one
// takes its place.
//
// A turn's loud readings (its 90th percentile) are compared with the noise's loud readings, so the noise's
// own ups and downs don't count as a signal. Most beacons can't be heard at any one time, so the lower
// quarter of a band's last turns is the noise alone.
#include "beacons.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ox::online::bands {
namespace {
constexpr int heard_db = 6;
constexpr int heard_samples = 4;  // at least so many as loud as that, so a crackle isn't a beacon
constexpr double settle_s = 0.5;  // after the radio was turned, and for clocks that are a little off
constexpr size_t enough_samples = 8, most_samples = 400;
constexpr size_t noise_turns = beacon_count, enough_turns = 3;
constexpr float noise_spread_db = 3;  // about, between its quiet and its loud readings

int64_t turn_number(double utc) {
    return static_cast<int64_t>(std::floor(utc / beacon_turn_s));
}

int turn_in_round(double utc) {
    return static_cast<int>(((turn_number(utc) % beacon_count) + beacon_count) % beacon_count);
}

float percentile(std::vector<float> values, int p) {
    const auto at = values.begin() + static_cast<long>((values.size() - 1) * static_cast<size_t>(p) / 100);
    std::nth_element(values.begin(), at, values.end());
    return *at;
}
}  // namespace

const std::array<Beacon, beacon_count> beacons{{
    {"4U1UN", "New York, UN", "FN30as"},
    {"VE8AT", "Eureka, Canada", "EQ79ax"},
    {"W6WX", "California, USA", "CM97bd"},
    {"KH6RS", "Maui, Hawaii", "BL10ts"},
    {"ZL6B", "Masterton, NZ", "RE78tw"},
    {"VK6RBP", "Perth, Australia", "OF87av"},
    {"JA2IGY", "Mt Asama, Japan", "PM84jk"},
    {"RR9O", "Novosibirsk, Russia", "NO14kx"},
    {"VR2B", "Hong Kong", "OL72bg"},
    {"4S7B", "Colombo, Sri Lanka", "MJ96wv"},
    {"ZS6DN", "Pretoria, S. Africa", "KG44dc"},
    {"5Z4B", "Nairobi, Kenya", "KI88ks"},
    {"4X6TU", "Tel Aviv, Israel", "KM72jb"},
    {"OH2B", "Lohja, Finland", "KP20dh"},
    {"CS3B", "Madeira, Portugal", "IM12or"},
    {"LU4AA", "Buenos Aires, Arg.", "GF05tj"},
    {"OA4B", "Lima, Peru", "FH17mw"},
    {"YV5B", "Caracas, Venezuela", "FJ69cc"},
}};

int beacon_on(int band, double utc) {
    return (turn_in_round(utc) - band + beacon_count) % beacon_count;
}

int beacon_band_of(int beacon, double utc) {
    const int band = (turn_in_round(utc) - beacon + beacon_count) % beacon_count;
    return band < beacon_band_count ? band : -1;
}

int beacon_band_at(int64_t hz) {
    for (int b = 0; b < beacon_band_count; ++b)
        if (std::abs(hz - beacon_bands[static_cast<size_t>(b)].hz) <= 500) return b;
    return -1;
}

double weakest_power_w(int snr_db) {
    if (snr_db >= heard_db + 30) return 0.1;
    if (snr_db >= heard_db + 20) return 1;
    return snr_db >= heard_db + 10 ? 10 : 100;
}

int band_to_hear(int choice, int follow, double utc) {
    if (const int there = follow < 0 ? -1 : beacon_band_of(follow, utc); there >= 0) return there;
    if (choice >= 0) return choice;
    return static_cast<int>(static_cast<int64_t>(utc / beacon_round_s) % beacon_band_count);
}

void Scores::begin(int64_t number) {
    score();
    turn_ = {number, -1, State::fresh, {}};
}

void Scores::retuned(double utc) {
    if (turn_number(utc) != turn_.number) begin(turn_number(utc));
    if (std::fmod(utc, beacon_turn_s) >= settle_s) turn_.state = State::spoilt;
}

void Scores::sample(double utc, int band, float dbm) {
    if (turn_number(utc) != turn_.number) begin(turn_number(utc));
    // Until then the radio may still be on its way here.
    if (std::fmod(utc, beacon_turn_s) < settle_s) return;
    if (turn_.state == State::fresh) turn_.band = band, turn_.state = State::counting;
    if (band != turn_.band || band < 0) turn_.state = State::spoilt;
    if (turn_.state == State::counting && std::isfinite(dbm) && turn_.dbm.size() < most_samples)
        turn_.dbm.push_back(dbm);
}

void Scores::score() {
    if (turn_.state != State::counting || turn_.dbm.size() < enough_samples) return;
    const float quiet = percentile(turn_.dbm, 20), loud = percentile(turn_.dbm, 90);
    std::deque<float>& before = loud_[static_cast<size_t>(turn_.band)];
    before.push_back(loud);
    if (before.size() > noise_turns) before.pop_front();
    // Until a few turns are known, this one's own quiet part stands for the noise.
    const float noise = before.size() < enough_turns ? quiet + noise_spread_db
                                                     : percentile({before.begin(), before.end()}, 25);
    const auto over =
        std::count_if(turn_.dbm.begin(), turn_.dbm.end(), [&](float dbm) { return dbm >= noise + heard_db; });
    const double began = static_cast<double>(turn_.number) * beacon_turn_s;
    const float snr = std::clamp(loud - noise, -60.0f, 99.0f);
    heard_.at(static_cast<size_t>(beacon_on(turn_.band, began))).at(static_cast<size_t>(turn_.band)) = {
        began, snr >= heard_db && over >= heard_samples, static_cast<int>(std::lround(snr))};
}

nlohmann::json Scores::kept() const {
    nlohmann::json all = nlohmann::json::array();
    for (const auto& beacon : heard_)
        for (const Heard& h : beacon) all.push_back({h.when, h.heard, h.snr_db});
    return all;
}

void Scores::take_kept(const nlohmann::json& kept) {
    if (!kept.is_array() || kept.size() != beacon_count * beacon_band_count) return;
    try {
        for (size_t i = 0; i < kept.size(); ++i)
            heard_[i / beacon_band_count][i % beacon_band_count] = {
                kept[i].at(0).get<double>(), kept[i].at(1).get<bool>(), kept[i].at(2).get<int>()};
    } catch (const nlohmann::json::exception&) {
        heard_ = {};
    }
}
}  // namespace ox::online::bands
