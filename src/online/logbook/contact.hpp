#pragma once
// A contact on its way to a site, as the Logbook gives it out, and the text files that logging programs and
// sites read and write (ADIF, https://www.adif.org/318/ADIF_318.htm).
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ox::online::logbook {
using json = nlohmann::json;
using Fields = std::map<std::string, std::string>;  // by ADIF's names, in small letters

struct Contact {
    int64_t id = 0;
    int64_t at = 0;    // when it began, UTC
    int64_t told = 0;  // when it was last said how this one stands
    Fields fields;
    std::string reason;  // what was said then

    const std::string& operator[](const std::string& name) const;  // empty when it isn't said
};
// From the Logbook's `uploads` and `upload_done`.
Contact contact_from(const json& row);

// Only plain letters, as ADIF has it: a field with any other is left out.
std::string adif_field(const std::string& name, const std::string& value);
// All that a site has any use for, with <EOR>.
std::string adif_record(const Contact& contact);

// A file from a site, one contact after the other. Whatever a stranger wrote into it, this ends.
class AdifFile {
public:
    explicit AdifFile(std::string text);
    std::optional<Fields> next();  // nothing at the end
    const Fields& top() const { return top_; }
    bool has_top() const { return has_top_; }

private:
    bool tag(std::string& name, std::string& value);

    std::string text_;
    size_t at_ = 0;
    Fields top_;
    bool has_top_ = false;
};

// A site says that the other station has this contact too.
struct Confirmed {
    std::string call, band, mode, submode;
    std::string date, time;  // of the contact: "20261231", "2015"
    std::string on;          // the day it was confirmed, or empty
};
// From one contact of a file. on: the names of the field with that day, the first that is there counts.
// Nothing when it doesn't say who, when and on which band.
std::optional<Confirmed> confirmed_from(const Fields& fields, const std::vector<std::string>& on);
json to_json(const Confirmed& c);

// "2026-12-31", "2026-12-31 20:00:00" or "20261231" as ADIF's "20261231". Empty for anything else.
std::string adif_day(const std::string& text);
}  // namespace ox::online::logbook
