#pragma once
// One reading of the antenna: when what the radio's meter says can be believed.
//
// After each move the power climbs from nothing, and the SWR reads too low on the way up. So a reading waits
// until the power has stopped climbing, and is then the mean of three.
#include <chrono>
#include <optional>

#include "common/loop.hpp"

namespace ox::antenna {
// The tests have less time.
struct Pace {
    Millis settles{850};  // tested on 40 m and 80 m with OpenX6X00, together with the next one
    Millis flat{300};     // without the power climbing
    Millis limit{3000};   // no signal for this long, and there is no reading. Nor without news of the meter
    Millis pause{400};    // with nothing on the air, so that no relay switches under power
};

class Reading {
public:
    using Time = std::chrono::steady_clock::time_point;

    Reading(const Pace& pace, Time moved) : pace_(pace), moved_(moved), climbs_since_(moved) {}

    // For each time the meter says something; swr is 0 when it says none. True when the reading is over.
    bool meter(Time now, double watts, double swr);

    // Nothing when no signal went out. Only once it's over.
    std::optional<double> swr() const;

private:
    Pace pace_;
    Time moved_, climbs_since_, rose_;
    int most_ = 0, count_ = 0;  // most_ in tenths of a watt, as the meter has them
    double sum_ = 0;
};
}  // namespace ox::antenna
