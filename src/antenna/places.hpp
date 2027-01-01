#pragma once
// Where a sweep may go: the edges of each band, how much of it, and what it steps over.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "common/bands.hpp"

namespace ox::antenna {
constexpr const char* elsewhere = "elsewhere";  // outside the ham bands, in place of a band's name

// What one sweep goes over, from edge to edge.
struct Stretch {
    std::string band;  // "20m", or elsewhere
    int64_t from_hz = 0, to_hz = 0;
    bool whole = false;  // all of a ham band
    int width_hz = 0;    // as it was chosen: 0 for all of it
    bool operator==(const Stretch&) const = default;
};

// What the settings say about it.
struct Allowed {
    int region = 1;
    bool anywhere = false;            // TX allowed
    std::vector<Range> transverters;  // the radio sends somewhere else for these, and into a box
    bool operator==(const Allowed& other) const;
};
bool on_transverter(int64_t hz, const Allowed& allowed);

// The band that hz is on, or what is around it. Nothing where nobody may send.
std::optional<Stretch> around(int64_t hz, int width_hz, const Allowed& allowed);
// What there is to choose from there, the widest first, without 0.
std::vector<int> widths(int64_t hz, const Allowed& allowed);
// Each ham band from 1.8 to 50 MHz, lowest first.
std::vector<Stretch> all_bands(const Allowed& allowed);

// Evenly spaced over all of it. What it steps over is left out, so there can be fewer, or none.
std::vector<int64_t> points(const Stretch& stretch, int count, const Allowed& allowed);
bool steps_over(int64_t hz);
}  // namespace ox::antenna
