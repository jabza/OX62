#pragma once
// A contact, in the words of ADIF, which all logging programs read: https://www.adif.org/318/ADIF_318.htm
// In JSON it has every one of contact_fields(), as text and empty when not known, and beside them
//   at      when it began, in UTC seconds: qso_date and time_on once more, to sort and search by
//   fields  {NAME: value} for whatever else its own log said about it
//   filled  the names of the fields that were filled in from HamQTH or an earlier contact, and not typed
#include <map>
#include <string>
#include <vector>

#include "common/bus.hpp"

namespace ox {
const std::vector<std::string>& contact_fields();
const json& empty_contact();

// `old` with what is `given` changed, or Refused with a sentence. Besides ADIF's fields it takes what the
// radio says instead: hz, at, at_off, any name of a mode, and reference or my_reference, with a kind if
// known. Of a saved contact only what is given is checked: an old log may not say everything.
json check_contact(const json& given, const json& old);

// Out of somebody's log, by ADIF's names in capitals. Only without a callsign and a date it's Refused.
json contact_from_log(const std::map<std::string, std::string>& log);

// Those of the names that something can be filled in for: name, qth and gridsquare.
json only_filled(const json& names);

// What the screens show, made out of the rest: hz, mode_name, reference, kind, my_reference and my_kind, and
// the reports with what was given in a contest behind them.
void add_shown(json& contact);
}  // namespace ox
