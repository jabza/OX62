#pragma once
// The Digital service: every mode that isn't voice or Morse, read and sent. One mode is open at a time, with
// one reader.
//
// ---- What it offers (docs/services.md says what the doors are)
//
// Time is UTC in seconds, everything else ends in its unit. null is what isn't known or isn't there.
//
// Look
//
//   state     by (null when nothing is open, "person", or the service that listens: "mcp", "online" or
//             "system"), mode (ft8 ft4 ft2 js8 wspr rtty psk31 psk63 olivia sstv hfdl, and only for services
//             wefax navtex time_station), kind ("" when the mode has none),
//             doing ("listening", "reading", "armed": will send by itself, "sending"),
//             hz, band, turn_s and turn_time (this turn's length and beginning),
//             mark_hz, mark_busy (somebody else is on it), watts,
//             sending (null, or {text, done: characters that are out, ends_time, part, parts, name: the
//             device on the web page}),
//             can_send (null, or the sentence that says why not),
//             clock_off_s (+ is fast), auto (FT8, FT4 and FT2: on or off),
//             notice (null, or a sentence for the second status line)
//   rows      FT8, FT4, FT2, oldest first: [{id, time, text, call, to, grid, country, flag, lat, lon,
//             placed_by ("grid", "country"), km, snr_db, late_s, mark_hz, is ("cq", "to_you", "yours",
//             "other"), tag (null, "new" for a new country, "worked", which the screens call Contacted)}].
//             call is null when it didn't come through for certain: that row can't be answered
//   exchange  FT8, FT4, FT2: null, or the contact under way: {call, step ("call", "report", "r_report",
//             "confirmation", "goodbye": what we send), try, tries, sent_db, received_db}. It's saved by
//             itself, so there is no Save QSO here
//   messages  JS8, oldest first: as rows, and speed, complete, yours
//   stations  JS8: one row for each, newest first: the last message of each, as in messages, and
//             hears_you_db, hears_you_time
//   text      RTTY, PSK31, PSK63, Olivia: {lines [{time, text, yours, calls [[start, length]], hz}], quality
//             ("none", "weak", "fair", "clear"), heard_calls [{call, time}], squelch, signals_hz []}.
//             A callsign in running text counts after "de" or when it was read twice, and never when the
//             reader isn't sure of it. hz is null, but for a line that says where you tuned to
//   contact   RTTY, PSK31, PSK63, Olivia, JS8, SSTV: the page of who the person talks to: {call, sent,
//             received, name, grid, country, km, time (first sent to them), hz, mode, heard_time, saved,
//             can_save (null, or the sentence that says why not), before (null, or {time, band, mode}: the
//             last contact in the Logbook), calls [] (the pages there are)}
//   wording   {messages [{name ("cq", "answer", "report", "goodbye", and JS8's own), text, sends: exactly
//             what would go out, or null while it isn't known to whom}], likely: the name of the one that
//             comes next}
//   spots     WSPR, newest first: {spots [{time, call, grid, country, flag, lat, lon, placed_by, km,
//             power_dbm, band, snr_db, drift_hz, late_s, hz}], send_every (0 when the beacon is off),
//             next_time, every (what the person chose last)}
//   pictures  SSTV, newest first: {pictures [{file, time, hz, kind, complete, yours, name, note, bytes}],
//             now (as picture_now)}
//   picture_now
//             SSTV: null, or the one that comes in: {file, kind, percent, left_s}
//   picture_to_send
//             SSTV: null, or what picture_try made: {file (in /run/ox62), kind, top, bottom (the words on
//             it), s (how long it takes)}
//   aircraft, aircraft_messages, aircraft_signals, ground_stations
//             HFDL: [{flight, registration, lat, lon, km, direction, time, text, count}], [{flight,
//             registration, time, text}], {count, since_time: how much was read on this frequency}, [{id,
//             name, lat, lon, km, khz [], here}]
//   places {mode, kind}
//             where a mode is used, for whoever tunes there: {low_hz, high_hz (the filter), places [{band,
//             hz, mode ("usb-d")}]}
//   chart     wefax: null, or {file, time, hz, lines, ended, complete, mark (0 to 100, how clear it is, null
//             until it has ended)}; the file grows, 1809 wide and grey
//   warnings  navtex, newest first: [{id, time, letter, kind, number, text, missing, complete}]
//   time_station
//             null, or {step ("listening", "heard", "done", "failed"), hz, name, and with done ahead_s (+ is
//             how much the clock has to go forward), with failed words}. One that was begun always ends
//             with done or failed
//   decoding  the last looks at a turn: [{mode, turn_time, sound_s, took_s, messages, cores}]
//
// Listen. While a person has a mode open, MCP and the other services are refused all of these. Their close
// does nothing then.
//
//   open {mode, kind}     without them, what was open last. For a person this borrows the radio and tunes
//                         it. A service that asks (MCP, Bands, Weather) has borrowed and tuned the radio
//                         itself, and gives way to a person
//   close                 stops what is sent, and gives the radio back
//   band {by}             the mode's next frequency, round from the last to the first
//   tune {hz}             another frequency in the same mode
//   mark {hz}             where you listen and send
//   clear_spot            the mark goes to a free place
//   next_signal           RTTY, PSK31, PSK63, Olivia: the mark goes to the next signal
//   squelch {on}          the same modes
//   ground_station {id}   HFDL
//   start_now             SSTV: draws from the middle of a picture
//   time_station_start, time_station_stop    from System only
//
// Change
//
//   wording {name, text}                      "" brings the usual words back
//   talk_to {call}                            another person's page
//   contact {fields}                          corrects this one
//   contact_save
//   touched                                   a person is at the radio or at the web page, for Auto
//   picture_add {file}                        from the web page's folder
//   picture_change {file, name, note}, picture_delete {file}
//   picture_try {file, words, kind, to, report}
//                                             draws what picture would send, for picture_to_send
//
// Send. All of them may carry user and name, for whom they are. Each is refused while somebody else's is
// under way, and what it began ends when the one who asked is gone.
//
//   answer {id}           a row of FT8, FT4 or FT2: works the contact to its end and saves it
//   call_cq               and in JS8 one CQ
//   auto {on}             FT8, FT4, FT2: answers callers, and CQs from whoever is new. Off after 30 minutes
//                         in which nobody touched the radio
//   say {text, to}        typed words
//   message {which, to}   one of wording, by its name there
//   heartbeat             JS8
//   beacon {every}        WSPR: one turn in so many, 0 to stop
//   picture {file, words ("cq", "call", "reply", "73"), kind, to, report}
//                         SSTV. All of them can be left out. file is one of pictures
//   watts {watts}
//   stop                  all of it, Auto and the beacon too
//
// ---- How it's built
//
// This class opens and closes modes, and is what the four parts (part.hpp) work through. Reader and Sender
// are what a mode is made of, Ears brings the sound, OnAir sends, Borrow has the radio, Kept remembers.
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "asker.hpp"
#include "borrow.hpp"
#include "common/bus.hpp"
#include "common/settings.hpp"
#include "ears.hpp"
#include "kept.hpp"
#include "on_air.hpp"
#include "part.hpp"

namespace ox::digital {
// What is open.
struct Open {
    const Mode* mode;
    const Kind* kind;
    std::string by;  // "person", or a service
    int64_t hz = 0;  // the dial, and where it is
    std::string band;
    float mark_hz = 0;  // 0 when the mode has none
};

class Digital {
public:
    explicit Digital(Bus& bus, Clock clock = Clock());
    ~Digital();
    Digital(const Digital&) = delete;
    Digital& operator=(const Digital&) = delete;

    // Before the loop runs. The service is there as soon as it knows the settings and what it kept. A mode
    // takes the place of one with the same name, as the tests bring their own.
    void add(std::unique_ptr<Part> part);

    // ---- For the parts

    Service& service() { return service_; }  // for Look and Change; Listen goes through on_listen()
    Loop& loop() { return service_.loop(); }
    const Clock& clock() const { return clock_; }
    Settings& settings() { return settings_; }
    Kept& kept() { return kept_; }
    Me me() const;
    const json& radio() const { return radio_state_; }  // Radio's state, null while it's away

    // An action on Listen. MCP is refused while a person has a mode open, as it would change what they see.
    void on_listen(const std::string& action, Service::Handler fn);

    const Open* open_now() const { return open_ ? &*open_ : nullptr; }
    std::optional<Turn> turn_now() const { return turns_.now(); }
    // Opens a mode with the radio borrowed for listening only, and tuned there. For System's time station.
    void open_to_listen(const std::string& mode, int64_t hz, const Caller& caller);
    void close();
    void tune(int64_t hz);
    void mark(float hz);
    std::optional<float> quiet_spot() const;
    void talking_to(const std::string& call);  // "" for nobody
    double watts() const;                      // that the open mode sends with

    // Every action on Send begins with this. It refuses, with the sentence for the person, whatever can't be
    // sent now; or it takes down who asked. Without that, send() doesn't work.
    void asked_by(const json& args, const Caller& caller);
    // Sends a message to its end, over as many turns as it takes. turn_begins is the turn it starts in, and
    // is left out for a mode without turns. It takes the place of what was going out. Not in time any more:
    // Part::sent(false).
    void send(const Message& message, double turn_begins = 0);
    // The latest moment for a press to go out in the turn that has begun, in seconds into it.
    double latest_s() const { return open_ ? open_->kind->late_s : 0; }
    bool sending() const { return on_air_.busy() || !waves_.empty() || making_; }
    // What is going out, or about to, ends here. What is armed stays armed, and when nothing is, others may
    // send again.
    void silence();
    // Ends all of it, as Stop does. With words, the person is told them.
    void stop(const std::string& why = "");

    void tell(const std::string& words, const std::string& kind = "info");  // a small message on the screen
    void changed();  // something in `state`: what is armed, or Auto

private:
    // Look and the doors
    static std::string who(const Caller& caller);  // "person", or a service
    void offer();
    json state() const;
    json on_the_air() const;
    json places(const json& args) const;
    std::optional<std::string> why_not_send() const;
    std::optional<std::string> notice() const;

    // Opening
    const Mode& find(const std::string& name) const;
    const Mode& last_mode() const;
    json open(const json& args, const Caller& caller);
    void begin(const Mode& mode, const Kind& kind, const std::string& by, int64_t hz);
    int64_t where(const Mode& mode, const Kind& kind, const std::string& by) const;
    void begin_reading();
    void end_reading();
    void leave();

    // Where the radio is
    bool has_radio() const;
    int region() const;
    std::string band_name(int64_t hz) const;
    std::vector<Place> places_of(const Mode& mode, const Kind& kind) const;
    float clamp_mark(float hz) const;
    static std::string radio_mode(const Mode& mode, int64_t hz);
    Wanted wanted(int64_t hz) const;
    void band(int by);
    void arrived();
    void lost(const std::string& why);
    void moved();
    void radio_says(const json& state);
    void follow_dial();
    void turn(const Turn& t);

    // What the reader brings
    Finds finds();
    void effort(const Effort& e);

    // Sending
    bool in_another_mode() const;
    void check_who_sends();
    void ready(std::vector<Wave> waves);
    void go();
    void began();
    void ended(End how, const std::string& why);
    void drop();
    void let_go_of_asker();
    void set_watts(double watts);

    Service service_;
    Clock clock_;
    Settings settings_;
    Kept kept_;
    Client radio_, display_;
    json radio_state_, told_;

    std::vector<std::unique_ptr<Part>> parts_;
    std::vector<Mode> modes_;

    std::optional<Open> open_;
    std::map<std::string, Bus::Watch> openers_;  // the mode closes when the last of them is gone
    Me me_;                                      // that the reader began with
    Borrow borrow_;
    Turns turns_;
    ClockOff clock_off_;
    std::unique_ptr<Ears> ears_;
    std::unique_ptr<Reader> reader_;
    std::unique_ptr<Sender> sender_;
    bool lsb_ = false;  // what the reader and the sender began with
    bool deaf_ = false, reading_ = false;
    std::deque<json> decoding_;

    Asker asker_;
    OnAir on_air_;
    std::vector<Wave> waves_;  // what is going out, and which of them
    size_t part_ = 0, length_ = 0;
    double turn_begins_ = 0;
    bool making_ = false;
    int message_ = 0;  // a sender that is late answers for an earlier one
    Loop::Id ticking_ = 0;
    bool telling_ = false;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::digital
