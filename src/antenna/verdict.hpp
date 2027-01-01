#pragma once
// What a sweep says about an antenna, in words. At one watt the meter reads low, so a number would make a bad
// antenna look fine.
#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace ox::antenna {
// What the meter shows, and not the real SWR: 1.3 is really about 2, and 2.2 about 4. They come from one
// radio and one analyser, and everything that draws or judges takes them from here.
constexpr double good_up_to = 1.3, fair_up_to = 2.2;
constexpr double no_match_from = 3.0;

struct Point {
    int64_t hz = 0;
    std::optional<double> reading;  // nothing when no signal went out there
};

struct Sweep {
    double swept = 0;  // UTC, when it was over
    double watts = 0;
    bool whole = false;   // all of a ham band, so that its edges are the band's
    bool smooth = false;  // many readings close together, so a line through them is drawn smooth
    std::vector<Point> readings;
};

struct Verdict {
    std::optional<int64_t> best_hz, good_from_hz, good_to_hz;
    std::string best_word = "none";  // or good, fair, poor
    std::string advice = "none";     // or no_match, too_long, too_short, poor, usable, good_all, good_part
};

// The line as it's drawn, with a value or nothing for each reading.
std::vector<std::optional<double>> line(const Sweep& sweep);
Verdict judge(const Sweep& sweep);

// As Settings keeps it, and back. What isn't one gives nothing.
nlohmann::json kept_as(const Sweep& sweep);
std::optional<Sweep> kept_from(const nlohmann::json& j);
// For the screens: the same, with the line and the verdict.
nlohmann::json shown_as(const Sweep& sweep);
}  // namespace ox::antenna
