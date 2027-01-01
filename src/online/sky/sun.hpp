#pragma once
// The sun's figures, as NOAA's Space Weather Prediction Center publishes them, read out of its files. Each
// gives nothing when its file is broken, or says something the sun can't do.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ox::online {
// How many sunspots are expected, month by month. It's what the forecast counts with, and not today's.
struct Sunspots {
    int first = 0;  // the first month: year * 12 + month - 1
    std::vector<double> number;

    double in(int year, int month) const;  // beyond either end, that end
};
// As it was when this version was made, for a radio that was never online: to the end of 2030.
const Sunspots& built_in_sunspots();

std::optional<Sunspots> read_sunspots(std::string_view body);

struct Figure {
    double value = 0;
    double time = 0;  // UTC: when it was measured, for K the end of its three hours
};
std::optional<Figure> read_flux(std::string_view body);
std::optional<Figure> read_k(std::string_view body);

struct Flare {
    std::string size;  // "M2.1", as the last one was at its strongest, or how it is now. Small ones too
    double time = 0;
};
std::optional<Flare> read_flare(std::string_view body);
// 0 for a small one that nobody notices, then larger and larger from M1 on.
double strength_of(const std::string& size);
}  // namespace ox::online
