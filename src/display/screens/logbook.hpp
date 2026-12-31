#pragma once
// What the pages of the Logbook share: which ones there are, what is remembered, and the lists' words.
#include <array>
#include <memory>
#include <string>
#include <vector>

#include "../display.hpp"

namespace ox::logbook {
enum class Page { contacts, heard, recordings, pictures };

// Every page and every form is one of these: what is only meant to last while the Logbook is open is
// forgotten with the last of them.
class LogbookScreen : public Screen {
public:
    explicit LogbookScreen(Display& d, Around around = Around::all);
    ~LogbookScreen() override;
};

std::unique_ptr<Screen> make_page(Display& display, Page page);
Button list_button(Display& display, Page now);  // List, which goes on to the next page

// ---- kept for good, in Settings, under one name for all of the Logbook

void when_remembered(Display& display, std::function<void()> then);  // then is called once it has come
const json& remembered(const char* what);
void remember(Display& display, const char* what, const json& value);

// ---- until the radio is switched off

struct Place {
    std::string band;       // or nothing for all of them
    bool yours = false;     // in Heard: only what you added yourself, whichever band
    int64_t id = 0;         // the chosen entry
    std::string call;       // and whose it is: on the map a station may stand there with another entry
    bool go_there = false;  // it isn't the chosen one yet, because its rows have to come first
};
Place& place_in(Page page);

// What the next contact from the same day starts with. Empty for one from now, and that is so again as soon
// as the radio sends.
json& before();

// ---- the words

std::string time_and_date(std::time_t utc);       // "31 Dec 00:14", or "9 Nov 2025" in another year
std::string your_time_and_date(std::time_t utc);  // the same where you are
std::string in_full(std::time_t utc);             // "31 December 00:14 UTC", for the questions
std::string clock_now();                          // "00:14 UTC"
std::string card_free(const Look& card);          // "24 GB free", of the memory card
std::string flag_of(const json& entry);           // "de"
// Hz and mode as one of them: "14.285 MHz USB", or "40m LSB" when only the band is known.
std::string where(const json& entry, const char* mode_field);

// How a contact stands: "Waiting", "Sent", "Confirmed", "Refused" or nothing.
struct Online {
    std::string word;
    bool waits = false, refused = false;    // at one of the sites
    std::vector<std::string> gone_to;       // the sites that have it, or are getting it now: "LoTW"
    std::vector<std::string> confirmed_by;  // "QRZ", "a paper card"
    std::string trouble;                    // "QRZ refused it: ...", or why it waits there
};
Online online(const json& contact);
// "QRZ", "LoTW and QRZ", "LoTW, QRZ and eQSL"
std::string list_words(const std::vector<std::string>& names);

struct Site {
    const char *id, *name;
};
extern const std::array<Site, 4> sites;
bool is_on(const Display& display, const Site& site);  // you've turned it on

// ---- the other pages

std::unique_ptr<Screen> make_contacts(Display& display);
std::unique_ptr<Screen> make_heard(Display& display);
std::unique_ptr<Screen> make_recordings(Display& display);
std::unique_ptr<Screen> make_pictures(Display& display);
std::unique_ptr<Screen> make_sites(Display& display);

void open_new_contact(Display& display);
// The one you're having: it begins with typing the callsign, or goes on with the one that isn't saved yet.
std::unique_ptr<Screen> make_contact_now(Display& display);
void open_contact(Display& display, int64_t id);
void open_new_heard(Display& display, const json& filled = json::object());
void open_heard(Display& display, const json& entry);

// The name and the note of a recording or a picture. What is typed is saved with that.
struct NamedFile {
    std::string service, action;  // who changes it: Sound's "recording_change"
    std::string file, name, note;
    std::string title, right;  // "Recording, 31 Dec 00:06" and "14.205 MHz USB, 0:42"
    std::string was;           // what it's called without a name of yours: "20m"
};
void open_name_and_note(Display& display, NamedFile file);
}  // namespace ox::logbook
