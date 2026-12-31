#pragma once
// Heard: the stations that the decoders have read, one row for each callsign, band and mode, and beside them
// what a person heard and wrote down. It's a table of our own and never goes out in a file for other
// programs.
#include <string>

#include "db.hpp"

namespace ox {
class Heard {
public:
    explicit Heard(Db& db) : db_(db) {}

    // Lists are asked for as in Logbook, with `source` ("you", "digital" or "morse") as well.
    json list(const json& which, const std::string& my_grid);
    json map(const json& which, const std::string& my_grid);  // the ones whose place is known

    // From a decoder. Entries that can't be right are left out. Answers how many were kept.
    int add(const json& entries, const std::string& source);

    // From a person. The answers are those of write_lines().
    json write(const json& entries, bool only_check);
    void change(const json& change);  // {id, and what's different}
    void remove(int64_t id);
    // What a decoder read and nobody has written anything to. Answers {deleted, stay}, and with only_count
    // deletes nothing yet.
    json clear(bool only_count = false);
    // An entry for a contact in somebody's log that was only heard. False when it's here already.
    bool take_from_log(const json& contact);

    void import_from(Db& theirs);

    // Whose country nobody has looked up yet. A callsign says it by itself, but only on a ham band. All else
    // is a name, which is found when a station is called that.
    struct Unknown {
        json calls = json::array(), names = json::array();
    };
    Unknown without_country();
    // {iso, lat, lon} of that country, or an empty name so that it isn't asked for ever.
    void set_country(const std::string& call, bool by_callsign, const std::string& country,
                     const json& found);

private:
    void hear(const json& entry, const std::string& source);
    int64_t insert(const json& row);
    int64_t same_entry(const json& row);  // the id of another one of yours like it, or 0
    Db& db_;
};
}  // namespace ox
