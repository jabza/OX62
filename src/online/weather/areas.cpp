#include "areas.hpp"

#include <algorithm>
#include <cstdlib>

namespace ox::online::weather {
namespace {
constexpr int64_t near_hz = 200;  // a dial that is a little off
}

const std::vector<Area>& areas() {
    static const std::vector<Area> all{
        {"Europe", {51.6, -0.4}, {2618500, 3855000, 4610000, 7880000, 8040000, 11086500, 13882500}, 0, 0},
        {"Athens", {37.9, 23.7}, {4481000, 8105000}, 4481000, 8105000},
        {"Boston", {42.3, -71.1}, {4235000, 6340500, 9110000, 12750000}, 4235000, 9110000},
        {"New Orleans", {29.9, -90.1}, {4317900, 8503900, 12789900, 17146400}, 4317900, 12789900},
        {"Pt. Reyes", {38.1, -122.9}, {4346000, 8682000, 12786000, 17151200, 22527000}, 4346000, 12786000},
        {"Kodiak", {57.8, -152.5}, {2054000, 4298000, 8459000, 12412500}, 4298000, 8459000},
        {"Honolulu", {21.4, -158.1}, {9982500, 11090000, 16135000, 23331500}, 9982500, 16135000}};
    return all;
}

const Area* area_called(const std::string& name) {
    for (const Area& a : areas())
        if (a.name == name) return &a;
    return nullptr;
}

const Area& nearest_area(const std::optional<Position>& you) {
    if (!you) return areas().front();
    return *std::min_element(areas().begin(), areas().end(), [&](const Area& a, const Area& b) {
        return km_between(*you, a.at) < km_between(*you, b.at);
    });
}

Sender sender_on(int64_t hz) {
    for (const Area& a : areas())
        for (const int64_t one : a.hz)
            if (std::abs(one - hz) <= near_hz) {
                const bool german = one == 3855000 || one == 7880000 || one == 13882500;
                return {a.name, a.name != "Europe" ? a.name : german ? "DWD" : "Northwood"};
            }
    return {};
}
}  // namespace ox::online::weather
