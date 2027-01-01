#pragma once
// The radio as this service uses it: borrowed from Radio, tuned, listened to, and given back. Only one of the
// things it does has the radio at a time, and that's its Job.
//
// It can't lead to sending. While the radio is borrowed nothing may be sent at all, but for one place: on a
// CB channel that a person chose to listen to, where the talk button works as on the main screen.
#include <functional>
#include <optional>
#include <string>

#include "common/bus.hpp"
#include "common/ring.hpp"
#include "common/settings.hpp"

namespace ox::scanner {
struct Spot {
    int64_t hz = 0;
    std::string mode;
    bool operator==(const Spot&) const = default;
};

// What gets told while it has the radio.
class Job {
public:
    virtual ~Job() = default;
    virtual void has_it() = 0;                      // from now on it can be tuned
    virtual void lost(const std::string& why) = 0;  // or it couldn't be had. A sentence
    virtual void reading(double dbm) = 0;           // where it tuned to last
    virtual void cant_tune() {}
    virtual void picture(const Line&) {}       // after pictures(true)
    virtual void person_tuned(const Spot&) {}  // somebody turned the dial meanwhile
};

// How it's borrowed. receive is laid over the person's settings, as in Radio's own "receive".
struct Hold {
    std::string why;
    bool silent = false;         // it's never heard
    bool quiet = false;          // not now. See Receiver::quiet()
    bool may_talk = false;       // a person can send, as if nothing had the radio
    bool ends_on_touch = false;  // for MCP: whoever touches the radio has it back
    json receive = json::object();
};

class Receiver {
public:
    Receiver(Bus& bus, Settings& settings);
    ~Receiver();

    // Throws a Refused when the radio can't be had now.
    void check_free() const;
    void take(Job& job, const Hold& hold);
    void tune(const Spot& to);
    // Without having it: the person's own dial goes there, as they asked.
    void send_person_to(const Spot& to);
    void receive(const json& more);
    void quiet(bool on);     // the speaker, while it only looks
    void pictures(bool on);  // the spectrum
    // stays: where it is now is the person's own place from now on. Otherwise the radio goes back to where it
    // was when it was first taken, whatever was listened to in between.
    void give_back(bool stays);
    bool has(const Job& job) const { return job_ == &job; }  // or has asked for it
    bool ready(const Job& job) const { return has(job) && has_; }
    bool in_use() const { return job_ != nullptr; }
    // The next give_back() goes to where the person is then, and not to where they were before.
    void forget_home() { home_.reset(); }

    // Whether it can be tuned there, itself or with a transverter in front of it.
    bool reaches(int64_t hz) const;
    const json& state() const { return state_; }  // Radio's, or null while it's away
    Spot dial() const;
    bool sending() const;
    void on_state(std::function<void()> fn) { changed_ = std::move(fn); }

private:
    void radio_says(const json& state);
    void radio_went();
    void lose(const std::string& why);
    void call(const std::string& action, const json& args, std::function<void(const Answer&)> fn = {});
    void read_pictures();

    Loop& loop_;
    Settings& settings_;
    Client radio_;
    RingReader ring_;
    std::function<void()> changed_;
    json state_;
    Job* job_ = nullptr;
    std::string why_;
    bool has_ = false, quiet_ = false;
    int turn_ = 0;              // answers to an earlier borrower are too late
    int asked_ = 0;             // tunes that Radio hasn't answered yet
    std::optional<Spot> at_;    // where it was tuned to
    std::optional<Spot> own_;   // the person's own place, as far as it's known
    std::optional<Spot> home_;  // and where they were at first
    Loop::Id reading_ = 0;
};
}  // namespace ox::scanner
