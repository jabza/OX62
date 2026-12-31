#pragma once
// How the radio itself is doing: how warm, how full, and what is on it.
#include "common/bus.hpp"
#include "screen.hpp"

namespace ox::system {
json temperature();  // {celsius}, or null in it when nothing can say
json card();      // {free_bytes, total_bytes, recordings_bytes, pictures_bytes, lists_bytes, backups_bytes,
                  // faults_bytes, low}
json versions();  // {ox62, built, linux}

// Says once after each start when the card is nearly full.
class CardWarning {
public:
    CardWarning(Loop& loop, Screen& screen);
};
}  // namespace ox::system
