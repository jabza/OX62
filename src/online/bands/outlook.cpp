#include "outlook.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "beacons.hpp"

namespace ox::online::bands {
namespace {
struct ForecastBand {
    const char* name;
    double mhz;
};
constexpr ForecastBand forecast_bands[] = {{"80m", 3.65},  {"60m", 5.35},  {"40m", 7.1},
                                           {"30m", 10.12}, {"20m", 14.15}, {"17m", 18.12},
                                           {"15m", 21.2},  {"12m", 24.94}, {"10m", 28.4}};

// Morse and the digital modes come through like this, a voice needs about 15 dB more. The forecast is for
// aerials that send equally in all directions, at both ends.
constexpr double comes_through_db = -12;

// Where the words begin: the part of all places and hours that is reached. Counted on 1 January 2027 with
// VOACAP for a whole year, from London, New York, Tokyo and Sydney, with 10, 80 and 160 sunspots and 5 watts,
// each for 9 bands by day and by night. All over the world that is good 12 %, fair 33 % and poor 55 % of the
// time, and up to 4,000 km good 23 %, fair 37 % and poor 40 %. Each of the four places has all three words,
// and so has each level of the sun.
constexpr double good = 0.14, fair = 0.06, near_good = 0.5, near_fair = 0.2;

constexpr double near_km = 4000, next_door_km = 300;  // what is next door is always reached
constexpr size_t enough_near = 3;

std::string word(double reached, double good_from, double fair_from) {
    return reached >= good_from ? "good" : reached >= fair_from ? "fair" : "poor";
}

double distance(const Position& home, size_t beacon) {
    return km_between(home, *grid_position(beacons[beacon].grid));
}

// The beacons up to 4,000 km away, or the nearest three where there are fewer.
std::vector<size_t> near_beacons(const Position& home) {
    std::vector<size_t> all;
    for (size_t i = 0; i < beacons.size(); ++i)
        if (distance(home, i) >= next_door_km) all.push_back(i);
    std::sort(all.begin(), all.end(),
              [&](size_t a, size_t b) { return distance(home, a) < distance(home, b); });
    size_t n = enough_near;
    while (n < all.size() && distance(home, all[n]) <= near_km) ++n;
    all.resize(n);
    return all;
}

// Which of VOACAP's hours, 1 to 24, have the sun up in the middle of the month.
std::vector<size_t> hours_with(bool sun, const Position& home, int year, int month) {
    std::tm date{};
    date.tm_year = year - 1900;
    date.tm_mon = month - 1;
    date.tm_mday = 15;
    const time_t midnight = timegm(&date);
    std::vector<size_t> hours;
    for (size_t h = 0; h < 24; ++h)
        if (sun_up(home, midnight + static_cast<time_t>((h + 1) % 24) * 3600) == sun) hours.push_back(h);
    return hours;
}

double reached(const Signals& signals, const std::vector<size_t>& places, const std::vector<size_t>& hours,
               size_t band, double power_db) {
    size_t n = 0;
    for (const size_t p : places)
        for (const size_t h : hours) n += signals[p][h][band] + power_db >= comes_through_db;
    return static_cast<double>(n) / static_cast<double>(places.size() * hours.size());
}
}  // namespace

const std::vector<std::string>& outlook_bands() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> all;
        for (const ForecastBand& b : forecast_bands) all.emplace_back(b.name);
        return all;
    }();
    return names;
}

std::vector<Circuit> outlook_circuits(const Position& home) {
    std::vector<double> mhz;
    for (const ForecastBand& b : forecast_bands) mhz.push_back(b.mhz);
    std::vector<Circuit> all;
    for (const Beacon& b : beacons) all.push_back({home, *grid_position(b.grid), mhz});
    return all;
}

std::map<std::string, Words> outlook(const Signals& signals, const Position& home, double watts, int year,
                                     int month) {
    std::vector<size_t> world(beacons.size());
    for (size_t i = 0; i < world.size(); ++i) world[i] = i;
    const std::vector<size_t> near = near_beacons(home);
    const double power_db = 10 * std::log10(std::max(watts, 0.01) / 1000);
    std::map<std::string, Words> all;
    for (const bool sun : {true, false}) {
        const std::vector<size_t> hours = hours_with(sun, home, year, month);
        if (hours.empty()) continue;  // the sun doesn't rise there in this month, or doesn't set
        for (size_t b = 0; b < outlook_bands().size(); ++b) {
            Words& w = all[outlook_bands()[b]];
            (sun ? w.day : w.night) = word(reached(signals, world, hours, b, power_db), good, fair);
            (sun ? w.near_day : w.near_night) =
                word(reached(signals, near, hours, b, power_db), near_good, near_fair);
        }
    }
    return all;
}
}  // namespace ox::online::bands
