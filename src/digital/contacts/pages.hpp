#pragma once
// The page for the station you talk to, in RTTY, PSK31, PSK63, Olivia, JS8 and SSTV. Everybody has one, for
// the last six. This decides whose page is open, when a contact can be saved, and whether what comes after
// that is a contact of its own. No clock and no band decides that, only messages.
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/bus.hpp"

namespace ox::digital::contacts {
struct Page {
    int64_t id = 0;
    std::string call, sent, received, name, grid;
    double began = 0;       // when we first sent to them, 0 before that
    double heard_time = 0;  // 0: never
    int64_t hz = 0;
    std::string band, mode;
    bool chosen = false;  // by the person, so nobody else's callsign takes its place
    bool over = false;    // a goodbye, or a CQ of ours
    bool left = false;    // we went somewhere else since
    bool saving = false, saved = false;
    int64_t entry = 0;  // in the Logbook
    json given;         // to it

    std::vector<std::string> typed;  // the fields that the person has filled in: what is heard doesn't count
    bool reported = false;           // `sent` went out, and isn't only what would
    int64_t confirmed_by = 0;        // the message with our callsign and a report in it
    bool afresh = false;             // the next one of those begins another contact
    double began_afresh = 0;
    std::string next_sent;  // the report that went out since

    bool begun() const { return began > 0 || !received.empty(); }
};

// Where and when something was heard or sent.
struct Place {
    double time = 0;
    int64_t hz = 0;
    std::string band, mode;
};

// What somebody said, as far as a page needs it.
struct Remark {
    int64_t message = 0;  // its number: a message is told again as it grows
    std::string from;
    bool to_us = false;
    std::string report, name, grid;
    bool goodbye = false;
    std::string strength;  // of what we heard, as the report they'd get in JS8
};

class Pages {
public:
    static constexpr size_t most = 6;

    // The report that goes out when the person doesn't choose another one: "599". Empty in JS8, where it's
    // how strongly they're heard.
    void usual_report(const std::string& report) { usual_ = report; }
    void went_away();  // another mode, or another frequency, or the app was closed

    // ---- What happens
    // pick_up: whoever is heard gets a page, also when it isn't for us.
    void heard(const Remark& said, const Place& at, bool pick_up);
    // To who has this page. report: the one in it, or empty.
    void sent(int64_t page, const std::string& report, bool goodbye, const Place& at);
    void answered_afresh(int64_t page);  // before sent(), when it was an answer
    void called_cq();

    // ---- What the person does. Each throws Refused with a sentence.
    void talk_to(const std::string& call);
    void correct(const json& fields);
    // The contact for the Logbook, and whose it is. Nothing when it's on its way there already.
    std::optional<std::pair<int64_t, json>> save(const Place& now);
    void saved(int64_t page, int64_t entry);
    void not_saved(int64_t page);

    // ---- What comes of it
    const Page* open() const;
    std::vector<std::string> calls() const;  // of all pages, the last heard first
    std::vector<json> take_corrections() { return std::exchange(corrections_, {}); }  // for the Logbook
    std::vector<std::string> unsaved() const;                                  // whom you could have saved
    std::vector<std::string> take_lost() { return std::exchange(lost_, {}); }  // and now can't any more
    json to_keep() const;
    void from_kept(const json& kept);

    static std::optional<std::string> why_not_save(const Page& page);

private:
    Page* find(const std::string& call);
    Page* by_id(int64_t id);
    Page& page_for(const std::string& call);
    Page& current();
    void make_room();
    void turn_to(const Page& page) { open_ = page.id; }
    bool may_turn(bool to_us) const;
    void confirmed(Page& page, const Remark& said, const Place& at);
    void rename(Page& page, const std::string& call);
    void tell_logbook(const Page& page, const char* field, const std::string& value);

    std::vector<Page> pages_;  // the last heard, or typed, at the end
    int64_t open_ = 0, next_ = 1;
    std::string usual_;
    std::vector<json> corrections_;
    std::vector<std::string> lost_;
};

json contact_of(const Page& page);  // as the Logbook takes it
}  // namespace ox::digital::contacts
