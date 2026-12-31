#pragma once
// The filter: three presets for each group of modes, or edges set by hand.
#include "common/bands.hpp"
#include "options.hpp"

namespace ox::radio {
// As a person sees them. In voice and digital modes they are where the sound begins and ends, in the others
// how far to each side of the frequency.
struct Edges {
    int low_hz = 0, high_hz = 0;
    bool operator==(const Edges&) const = default;
};

struct Filter {
    int preset = 1;  // 1 to 3, or 0 for the edges below
    Edges by_hand;
    bool operator==(const Filter&) const = default;
};

Edges edges_of(const Filter& f, Group group, const Options& options);
// These edges, brought to what the group can do.
Filter filter_by_hand(Edges wanted, Group group);
// As the chip wants them. It counts in the sound, so in Morse from the tone.
Edges chip_edges(Edges e, Group group, int tone_hz);
}  // namespace ox::radio
