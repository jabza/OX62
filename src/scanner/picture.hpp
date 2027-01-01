// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/birdie.c: Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF

#pragma once
// What can be read in one picture of the spectrum, or in several of the same place.
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "common/ring.hpp"

namespace ox::scanner {
// The filter's slopes at both ends of a picture, and the receiver's own spike in its middle. Nothing there
// says anything about the air.
constexpr size_t edge_points = 24, middle_points = 3;

double step_of(const Line& l);  // from one point to the next, in Hz
// Whether the radio was tuned there. The dial is on a point, and that isn't quite the middle of them.
bool taken_at(const Line& l, double dial_hz);
double hz_at(const Line& l, double point);
bool can_say(const Line& l, size_t point);  // not at an end, and not in the middle
// The lower quarter: what is there between the stations.
double floor_of(std::vector<float> db);
// The strongest between two frequencies, or nothing when the picture doesn't have them. ends is how many
// points at both ends don't count.
std::optional<double> strongest(const Line& l, double from_hz, double to_hz, size_t ends = edge_points);
// The lower quarter between two frequencies, and how much that is over a width, as the meter would say it.
std::optional<double> floor_between(const Line& l, double from_hz, double to_hz);
double in_width(double dbm_a_point, double step_hz, double width_hz);

struct Peak {
    double hz = 0, dbm = 0;
};
// The thin ones, well over the noise: a carrier, and nothing that carries a voice.
std::vector<Peak> peaks(const Line& l);

// The mean of several pictures of the same place. One that shows another place begins it anew.
class Mean {
public:
    void add(const Line& l);
    void clear() { lines_ = 0; }
    int lines() const { return lines_; }
    Line picture() const;  // its db are the means

private:
    Line last_;
    std::vector<double> watts_;
    int lines_ = 0;
};
}  // namespace ox::scanner
