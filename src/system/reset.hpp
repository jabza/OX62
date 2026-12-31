#pragma once
// A factory reset. It only writes down what is to go, and restarts: the rest happens at the next start,
// before anything has those files open, and carries on at the one after if the power goes meanwhile.
#include <string>

namespace ox::system {
void ask_for_reset(bool everything);

// `ox62-system --factory-reset`, at every start and before every other service. Does nothing unless it was
// asked for.
void reset_files();

// After that, Settings has to put the settings back itself, as Memories are in the same file and stay.
bool settings_to_reset();
void settings_are_reset();
}  // namespace ox::system
