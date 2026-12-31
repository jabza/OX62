#pragma once
// The text files with contacts that all logging programs read and write (ADIF's .adi):
// https://www.adif.org/318/ADIF_318.htm
#include <map>
#include <string>
#include <string_view>

#include "common/bus.hpp"

namespace ox {
// Fields that a program made up for itself have to be explained at the top of the file. By name in capitals:
// the type and the words, like {"MY_AMP", "S MY_AMP"}.
using OwnFields = std::map<std::string, std::string>;

// Contacts are as in contact.hpp.
std::string adif_file(const json& contacts, const OwnFields& own, int64_t now);

struct AdifLog {
    json contacts = json::array();
    OwnFields own;
    int unreadable = 0;  // left out, because they were cut off or don't say who and when
};
AdifLog read_adif(std::string_view file);

// Anything may be a field's name but for what would end it. Text between the fields, like "< 5 and > 3", is
// none.
bool is_field_name(const std::string& text);
// In UTF-8 when it was written in Latin-1, and without what isn't text.
std::string tidy(std::string_view value);
}  // namespace ox
