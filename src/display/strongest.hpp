#pragma once
// How strong the strongest moment of the last minute was on the frequency the radio is on. New in Heard
// starts with it: by the time you write it down they may have stopped talking.
#include <optional>

namespace ox {
void note_strength(double hz, double dbm);
std::optional<double> strongest_dbm(double hz);
}  // namespace ox
