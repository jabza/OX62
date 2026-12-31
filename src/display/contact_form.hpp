#pragma once
// The form of a contact or of a station you heard, the same wherever one is written down: the Logbook's
// pages, and Talking to in Digital modes and Morse. It's the list of rows inside somebody else's screen, and
// knows what each one starts as, what the inner ring makes of it and what a press asks for.
#include <ctime>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "buttons.hpp"
#include "keys.hpp"
#include "list.hpp"
#include "services.hpp"

namespace ox {
class Display;

enum class Fact {
    call,  // or a station's name, in Heard
    rst_sent,
    rst_rcvd,
    signal,
    name,
    place,
    grid,
    reference,
    my_reference,
    note,
    frequency,
    mode,
    power,
    my_call,
    my_grid,
    date,
    time,
    card_sent,
    card_rcvd,
};

class ContactForm {
public:
    struct Wish {
        std::vector<Fact> facts;  // the rows, in their order
        bool heard = false;       // a station you heard, and no contact
        // What is known already, by the names of Logbook's doors: "call", "hz", "mode", "reference".
        json filled = json::object();
        // What the one before had, when several from another day are written down one after the other:
        // carry().
        json before = json::object();
        // A saved one, as Logbook has it.
        json saved = nullptr;
    };
    ContactForm(Display& display, lv_obj_t* parent, Box box, Wish wish, std::function<void()> changed);

    void show();  // from update()
    bool turn(const Turn& turn);
    // Add or Correct with the row's name. An empty button where a press can do nothing.
    Button choice();
    void type(Fact fact);  // opens the keyboard for it

    // As text, the way it's typed: "14.285" or "20m", "2019-05-03", "14:31". Empty when it isn't known.
    std::string value(Fact fact) const;
    std::optional<std::time_t> moment() const;  // UTC, or nothing when there's no such date or time
    bool earlier() const;                       // more than an hour ago, so the radio says nothing about it
    bool today() const;
    std::string day() const;   // "3 May 2019"
    std::string band() const;  // "20m", or nothing outside the ham bands
    Fact chosen() const;
    void choose(Fact fact);

    // "An earlier contact: add its time.", "Turn the inner ring to change it." or "More below: date, time".
    std::string missing() const, status() const;
    std::string count() const;  // "1 of 16"

    // Only these can be changed, when there are any here, and why the others can't.
    std::vector<Fact> only = {};
    std::string why_not;
    void saved(json now);  // Logbook has another version of it

    bool touched() const;  // something is different from what is saved, or would be there by itself
    json given() const;    // for Logbook: everything of a new one, only what's different of a saved one
    json carry() const;    // for the next one's `before`
    json draft() const;    // what was typed, to go on with it another time
    void go_on_with(const json& draft);

private:
    Row row(Fact fact) const;
    std::string label(Fact fact) const;
    std::string start(Fact fact) const;
    std::string saved_value(Fact fact) const;
    std::string shown(Fact fact) const;
    std::string note(Fact fact) const;
    bool note_fits(Fact fact) const;
    std::string call_note() const;
    std::string found(Fact fact) const;  // in an earlier contact with them, or in HamQTH's list
    bool from_another_day() const;
    void follow_radio();
    void ask_about_them();
    void look_up();
    void set(Fact fact, std::string value);
    bool can(Fact fact) const;
    bool has_ring(Fact fact) const;
    bool has_ring() const { return can(chosen()) && has_ring(chosen()); }
    bool differs(Fact fact) const;
    bool turn_value(Fact fact, int clicks);
    std::string from_list(Fact fact, const std::vector<std::string>& all, int clicks);
    std::string next_report(const std::string& now, int clicks) const;
    std::string next_band(int clicks);
    std::string next_mode(const std::string& now, int clicks);
    std::string next_card(const std::string& now, int clicks) const;
    void turn_date(int days);
    void turn_time(int minutes);
    void type_time(const std::string& time);
    void type_number(Fact fact);
    std::vector<std::string> last_heard() const, last_places() const;

    Display& display_;
    Wish wish_;
    std::function<void()> changed_;
    List list_;
    std::map<Fact, std::string> typed_;
    std::map<Fact, std::string> before_ring_;  // what stood there before the ring took one from a list
    std::string frequency_;                    // the last whole one, for when the ring is back on its band
    std::string mode_;                         // the one it had before the ring
    bool date_by_time_ = false;                // the date is yesterday's because of the time that was typed
    std::string from_heard_;       // the callsign the ring took from Heard, which brings its grid square
    json radio_ = json::object();  // what the radio was doing when the callsign was typed
    std::string country_name_;
    std::string looked_up_;
    Look country_;
    // Only for a new one, and all but the first only for a contact.
    std::optional<Look> heard_, worked_, with_them_, last_, places_, callbook_;
};

// Hills, parks and so on that a contact has beside the one that is shown: "G/AB-123, EU-005".
std::string other_places(const json& contact, bool mine);

// New contact with what is known already filled in, by the names of Logbook's doors: {"call": "DL0CALL",
// "hz": 14285000, "mode": "usb", "reference": "DE-0123"}. For Log in Activity.
void open_new_contact(Display& display, const json& filled);
}  // namespace ox
