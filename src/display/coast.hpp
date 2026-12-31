#pragma once
#include <cstdint>

namespace ox {
extern const int16_t coast[][2];
extern const uint16_t coast_rings[];
extern const int coast_ring_count;
// Finer, for a map that is zoomed in: in hundredths of a degree.
extern const int16_t coast_near[][2];
extern const uint16_t coast_near_rings[];
extern const int coast_near_ring_count;
}  // namespace ox
