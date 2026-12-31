#include "ground_stations.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace ox::digital {
const std::vector<GroundStation>& ground_stations() {
    static const std::vector<GroundStation> all{
        {1,
         "San Francisco, California",
         {38.384587, -121.759647},
         {5508, 6559, 8927, 10081, 11327, 13276, 17919, 21934}},
        {2,
         "Molokai, Hawaii",
         {21.184428, -157.186846},
         {5514, 6565, 8912, 8936, 10027, 11312, 11348, 13276, 13312, 13324, 17919, 21937}},
        {3, "Reykjavik, Iceland", {63.847168, -22.455754}, {3900, 5720, 6712, 8977, 11184, 15025, 17985}},
        {4, "Riverhead, New York", {40.881922, -72.63762}, {5652, 6661, 8912, 11387, 13276, 17919, 21931}},
        {5, "Auckland, New Zealand", {-37.015757, 174.809637}, {5583, 6535, 8921, 10084, 13351, 17916}},
        {6, "Hat Yai, Thailand", {6.937536, 100.388451}, {5655, 6535, 8825, 10066, 13270, 17928, 21949}},
        {7, "Shannon, Ireland", {52.744089, -8.926752}, {2998, 3455, 5547, 6532, 8843, 8942, 10081, 11384}},
        {8,
         "Johannesburg, South Africa",
         {-26.129658, 28.206078},
         {3016, 4681, 5529, 8834, 11321, 13321, 17922, 21949}},
        {9,
         "Barrow, Alaska",
         {71.25849, -156.577447},
         {2944, 2992, 3007, 3497, 4654, 4687, 5529, 5538, 5544, 6646, 8927, 8936, 10027, 10093, 11354, 17919,
          17934, 21928, 21937}},
        {10,
         "Muan, South Korea",
         {35.032377, 126.238644},
         {2941, 5502, 6619, 8939, 10060, 13342, 17958, 21931}},
        {11, "Albrook, Panama", {9.084681, -79.373969}, {5589, 6589, 8894, 10063, 13264, 17901}},
        {13, "Santa Cruz, Bolivia", {-17.671199, -63.157088}, {4660, 6628, 8957, 11318, 13315, 17916, 21997}},
        {14, "Krasnoyarsk, Russia", {56.152603, 92.583337}, {5622, 6596, 8886, 10087, 13321, 17912, 21990}},
        {15,
         "Al Muharraq, Bahrain",
         {26.308529, 50.472318},
         {2986, 5544, 6646, 8885, 10030, 13312, 17967, 21982}},
        {16, "Agana, Guam", {13.488833, 144.828233}, {5451, 6652, 8927, 11306, 13312, 17919, 21928}},
        {17, "Canarias, Spain", {27.960945, -15.405608}, {6529, 8948, 11348, 13303, 17928, 21955}}};
    return all;
}

const GroundStation* ground_station(int id) {
    for (const GroundStation& s : ground_stations())
        if (s.id == id) return &s;
    return nullptr;
}

const GroundStation& nearest_ground_station(const Position* here) {
    constexpr int shannon = 7;
    if (!here) return *ground_station(shannon);
    const auto& all = ground_stations();
    return *std::min_element(all.begin(), all.end(), [&](const GroundStation& a, const GroundStation& b) {
        return km_between(*here, a.place) < km_between(*here, b.place);
    });
}

std::vector<int> best_first(const GroundStation& station, bool day) {
    const int wanted = day ? 10000 : 6000;
    std::vector<int> out = station.khz;
    const auto best = std::min_element(
        out.begin(), out.end(), [&](int a, int b) { return std::abs(a - wanted) < std::abs(b - wanted); });
    std::rotate(out.begin(), best, out.end());
    return out;
}

std::string direction(const Position& here, const Position& there) {
    constexpr double degree = std::numbers::pi / 180;
    const double a = here.lat * degree, b = there.lat * degree, east = (there.lon - here.lon) * degree;
    const double bearing = std::atan2(std::sin(east) * std::cos(b),
                                      std::cos(a) * std::sin(b) - std::sin(a) * std::cos(b) * std::cos(east));
    static const std::vector<std::string> names{"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    return names[static_cast<size_t>(std::lround(bearing / degree / 45) + 8) % 8];
}
}  // namespace ox::digital
