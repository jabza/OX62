#pragma once
// logbook.db: Contacts, the people you've talked to, and beside them Heard and what still has to go to a
// site. Nothing goes from Heard to Contacts by itself.
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "adif.hpp"
#include "db.hpp"
#include "heard.hpp"
#include "uploads.hpp"

namespace ox {
extern const Layout logbook_layout;

class Logbook {
    std::unique_ptr<Db> db_;

public:
    explicit Logbook(std::unique_ptr<Db> db) : db_(std::move(db)), heard(*db_), uploads(*db_) {}
    Heard heard;
    Uploads uploads;

    // Which ones is said the same way everywhere, with any of: search, band, mode, country, my_reference,
    // since, until. Lists take limit, offset and around too, and come newest first with how many there are in
    // total.
    json contacts(const json& which);
    // One row for each station whose place is known, with its newest contact.
    json contacts_map(const json& which);
    json contact(int64_t id);  // null when it's gone
    // by band, mode, country, my_reference, day, month or year: [{name, contacts, calls, last}, …]
    json summary(const json& which);
    // For each of {calls: [{call, country}], band, mode}: whether it, and its country, are in Contacts, and
    // when it was there last.
    json worked(const json& asked);
    // The bands that have anything in "contacts" or "heard", from the longest wave down.
    json bands(const std::string& list);

    // What is saved waits an hour for each of these sites, and can be corrected until then. {open: true} is
    // for one that isn't over yet: its hour begins when it's changed to false, or when the radio starts
    // again.
    //
    // The same station in the same minute is the same contact, pressed or typed twice. But Digital and Morse
    // know when a new one begins, also ten seconds after the goodbye: for them only the same second is.
    enum class Same { minute, second };
    int64_t add(const json& contact, const std::vector<std::string>& sites = {}, Same same = Same::minute);
    // From a paper log. The answers are those of write_lines().
    json add_lines(const json& contacts, const std::vector<std::string>& sites, bool only_check);
    // {id, and what's different}. One that has gone to a site is Refused, apart from its paper card.
    void change(const json& change, Same same = Same::minute);
    void remove(int64_t id);
    void after_start();

    // {name, text, contacts, next}: the contacts in parts of a thousand. next goes back in as `from` for the
    // part after this one, and is null after the last. contacts is how many there are in all.
    json export_adif(const json& which);
    // {added, already, heard, unreadable}. With only_count nothing is added yet.
    json import_adif(const std::string& text, bool only_count = false);
    // The same for a long file, one part after the other, with what it has come to so far. from: where this
    // part begins, 0 for a new file. more: the bytes after it. The answer's `next` is where the next part has
    // to begin, which can be a little before the end of this one, and null after the last.
    json import_part(const std::string& text, size_t from, size_t more, bool only_count);
    void export_to(const std::string& file);
    int import_from(const std::string& file);  // adds what isn't here yet, and answers how many contacts

    // Callsigns nobody has looked up the country of yet, and what Stations' country_of answers about them.
    json without_country();
    void set_countries(const json& found);

    // A site has these contacts from the other station as well: [{call, band, mode, submode, qso_date,
    // time_on, date}, …]. It only ever marks the contact that is meant. How many were found.
    int mark_confirmed(const std::string& site, const json& contacts);

private:
    // A file that is being brought in.
    struct Coming {
        AdifReader reader;
        size_t next = 0;
        bool only_count = false;
        int64_t newest = 0;           // what has a higher number came with this file
        std::set<std::string> lines;  // two of one file are only the same when the minute is
        std::set<int64_t> counted;    // each contact that was here before counts for one line
        int added = 0, already = 0, heard = 0, unreadable = 0;
    };
    void take(Coming& file, const AdifLog& log);
    Coming coming_;

    json row(int64_t id);  // as it's kept, or null
    // Others with the same callsign, band and mode between these two times: [{id, at}, …].
    json like(const json& contact, int64_t since, int64_t until);
    int64_t saved_already(const json& contact, Same same = Same::minute);  // the id of that one, or 0
    int64_t insert(const json& contact, const json& send_after = 0);
    int64_t insert_for(const std::vector<std::string>& sites, const json& contact, bool open);
    void fill_my_place(json& contact);
    void show(json& row);
    int import_contacts(Db& theirs);
    void keep_own(const std::string& name, const std::string& words);
};
}  // namespace ox
