// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January
// 2027.
//   src/swrscan_reading.h, swrscan.h and tools/swrscan_test.c, whose test is in tests/reading_test.cpp: they
//   name no author

#include "reading.hpp"

#include <cmath>

namespace ox::antenna {
namespace {
constexpr int reads = 3;
}

bool Reading::meter(Time now, double watts, double swr) {
    const int power = static_cast<int>(std::lround(watts * 10));
    const auto passed = now - moved_;
    // The radio can say 1.0 with nothing on the air. Such a gap begins the mean again, but never the time
    // that a reading may take.
    if (power <= 0 || swr <= 0) {
        climbs_since_ = now;
        most_ = count_ = 0;
        sum_ = 0;
        return passed >= pace_.limit;
    }
    // How much power there is in the end depends on the antenna, so it waits for it to stay the same.
    if (!count_) {
        if (power > most_ || power + 1 < most_) {
            most_ = power;
            rose_ = now;
        }
        if (now - climbs_since_ < pace_.settles) return false;
        if (now - rose_ < pace_.flat && passed < pace_.limit) return false;
    }
    sum_ += swr;
    return ++count_ == reads;
}

std::optional<double> Reading::swr() const {
    if (!count_) return {};
    return std::round(sum_ / count_ * 100) / 100;
}
}  // namespace ox::antenna
