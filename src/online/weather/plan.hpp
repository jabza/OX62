#pragma once
// SPDX-License-Identifier: GPL-3.0-only
// The timetable and the rules for following it are from tools/wefax_plan/plan.json and src/wefax/plan.c of
// OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later. Section 3 of that licence
// allows the GPL instead, and here it's version 3. Changed for OX62 in January 2027. They came from
// OlivLoze's fork (F4OLI), who listened for 48 hours to find it.
//
// Which weather charts Northwood and the German weather service send when, each on the frequency that comes
// in best in western Europe at its hour. And what the radio does with it: which chart is next, and which one
// it is that came in.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ox::online::weather {
struct Slot {
    int minute;   // it begins so many minutes after 00:00 UTC
    int seconds;  // the longest it lasts
    int64_t hz;   // the station's own frequency
    const char* station;
    int kind;           // in chart_kinds(), or -1
    const char* title;  // two with the same title within 16 hours are the same chart, sent again
};
std::span<const Slot> chart_plan();
std::span<const char* const>
chart_kinds();  // "Analysis", "Forecast 24 h" and so on, in the order they're listed

// Seconds since it began. Negative: it's still to come. From half a day before to half a day after.
double since(const Slot& slot, double utc);

// The chart that came in on this frequency, when it began about then. Null for one that isn't in the plan.
const Slot* slot_of(int64_t hz, double utc);

// The next one of a kind, or any with -1, and when it begins, UTC.
struct Coming {
    const Slot* slot;
    double time;
};
Coming next_of(int kind, double utc);

// Follows the plan for a radio that is on one frequency at a time.
class Follow {
public:
    // Where to be, called every few seconds. coming: when the chart began that is coming in now, if one is.
    // It's tuned 10 seconds early. One that is coming in is never cut off for the next.
    const Slot& now(double utc, std::optional<double> coming);
    // At the beginning: one is under way, and enough of it is still to come.
    bool joined() const { return joined_; }

private:
    const Slot* current_ = nullptr;
    double began_ = 0;  // the current one, UTC
    bool joined_ = false;
};
}  // namespace ox::online::weather
