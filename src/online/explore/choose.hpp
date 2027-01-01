#pragma once
// Puts the ideas in the order they're shown in, twelve at a time.
#include <set>

#include "idea.hpp"

namespace ox::online::explore {
constexpr size_t at_once = 12;

// show: "everything", "stations", "ham", "air_sea" or "mysteries".
bool belongs_to(const Idea& idea, const std::string& show);

// What is new to this person comes first, then what comes in best, then what is rarer. With varied, no twelve
// have more than two of one kind as long as there is something else, and they have at least one of each kind
// that there is. Of those with a single bar there is at most one in twelve, the last: a long shot.
Ideas choose(Ideas ideas, bool varied, const std::set<std::string>& explored);
}  // namespace ox::online::explore
