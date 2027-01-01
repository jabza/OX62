#pragma once
// How well each idea comes in here, now: the forecast from where it is sent, and what was really heard.
#include <map>
#include <tuple>

#include "../sky/voacap.hpp"
#include "idea.hpp"

namespace ox::online::explore {
// Every way that the ideas need, for the forecast of one hour. Each place is in it once.
std::vector<Circuit> ways(const Ideas& ideas, const Position& home);

// Fills in hz and bars, and leaves out what doesn't come in at all. signals answers ways(ideas, home). An
// idea of which nobody can say, as it isn't on shortwave or it isn't known where it comes from, is left out
// as well, unless it had its bars before.
Ideas with_bars(Ideas ideas, const std::vector<Circuit>& ways, const Signals& signals);

// Without a forecast: the frequency the list has first, and no bars.
Ideas without_bars(Ideas ideas);

// One more bar for where something was heard in the last hour.
void add_heard(Ideas& ideas, const std::vector<int64_t>& heard_hz);
}  // namespace ox::online::explore
