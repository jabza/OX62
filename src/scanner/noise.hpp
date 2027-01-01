#pragma once
// How strong the noise is on each ham band, and what it may come from. Everything here is a guess from shapes
// that are known, so it never says that it's certain.
#include <ctime>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "picture.hpp"

namespace ox::scanner {
// As wide as what you hear in SSB, so that the numbers say what the signal meter would.
constexpr double heard_hz = 2400;

// A place to look at: a ham band with what lies just outside it, or a frequency where internet on a phone
// line starts or stops.
struct NoisePlace {
    std::string band;                // empty for the second kind
    int64_t hz = 0;                  // the middle of the picture
    int64_t from_hz = 0, to_hz = 0;  // the band
    int64_t border_hz = 0;
};
std::vector<NoisePlace> noise_places(int region);
constexpr int noise_zoom = 1;  // the widest picture, 384 kHz

// What was seen there, twice, some seconds apart. Both are means of several pictures.
struct NoiseSeen {
    NoisePlace place;
    Line first, second;
};

// Between the stations: how strong, and where it's quietest.
struct BandNoise {
    std::string band;
    int64_t hz = 0;
    double dbm = 0;
};
BandNoise band_noise(const NoiseSeen& seen);
// The quietest place for the ear between two frequencies.
int64_t quietest(const Line& l, double from_hz, double to_hz, double width_hz);

// Humps at even distances, as the supply of a charger or a lamp makes them.
struct Humps {
    double step_hz = 0;
    double height_db = 0;
};
std::optional<Humps> humps_in(const Line& l);
// How far the same humps have moved meanwhile, in points.
int moved(const Line& before, const Line& after);

// 100 or 120 when it buzzes at twice the frequency of the mains.
std::optional<int> mains_buzz(std::span<const float> sound, int rate);
// What was heard on a band: nothing when it doesn't buzz.
struct NoiseHeard {
    std::string band;
    std::optional<int> buzz_hz;
};

// What was found when a measurement was kept.
struct NoiseKept {
    bool humps = false, day = false;
};

struct NoiseKind {
    std::string kind;  // "switching", "mains", "powerline", "phone_line", "solar", "clocks", "nature",
                       // "none" or "unknown"
    std::string name;  // "A switching power supply: ..."
    std::string why;
    std::string sure;    // "Fairly sure", "Perhaps" or "Not sure what it is"
    bool humps = false;  // for the next time
};
struct NoiseClues {
    std::vector<NoiseSeen> seen;
    std::vector<NoiseHeard> heard;
    std::vector<int64_t> birdies;  // lowest first
    bool day = false;
    std::optional<NoiseKept> kept;
    int region = 1;
};
NoiseKind noise_kind(const NoiseClues& clues);
}  // namespace ox::scanner
