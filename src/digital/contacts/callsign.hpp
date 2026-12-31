#pragma once
// Callsigns: what looks like one, who is the same station, and which of them FT8 can carry.
#include <string>
#include <string_view>

namespace ox::digital::contacts {
bool is_callsign(std::string_view word);
// "Q0ABC" of "PA/Q0ABC/P": the part that belongs to the person.
std::string base_call(std::string_view call);
bool same_station(std::string_view a, std::string_view b);

// FT8, FT4 and FT2 have room for two callsigns of the usual form and a grid square or a report. Of any other
// callsign a message can only spell out one, and has a code for the other station's.
bool usual_form(std::string_view call);
// Whether a whole contact between the two can be sent. Between two unusual ones no report fits.
bool can_talk(std::string_view a, std::string_view b);
}  // namespace ox::digital::contacts
