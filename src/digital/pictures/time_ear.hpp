#pragma once
// Listens to one frequency of the time stations, and says how far our clock is from theirs. No thread.
//
// The minute marks say it for a clock that is less than 30 seconds out. WWV also sends which minute it is.
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "minute_mark.hpp"
#include "time_code.hpp"
#include "wwv_date.hpp"

namespace ox::digital {
// RWM is alone on its frequencies. WWV, WWVH and BPM share theirs.
enum class TimeGroup { rwm, wwv };

// The dial is so far below the station: its tone is well inside the filter, and WWV's carrier too.
constexpr int64_t below_carrier(TimeGroup group) {
    return group == TimeGroup::rwm ? 1000 : 500;
}

// How many of the next five minutes begin with a mark that says UTC, for RWM. The others do always, or soon.
int marks_soon(TimeGroup group, double time);

struct TimeHeard {
    double s = 0;                    // of sound
    std::optional<double> clear_db;  // the station over the noise, after 5 s
    std::string name;                // of who was heard, "" for nobody yet
    std::optional<double> ahead_s;   // the station against our clock, once it's sure
    bool other_minute = false;       // it seems to send another minute than our clock has
};

class TimeEar {
public:
    // clock_is_set: false when our clock was never set. Then only the minute that WWV sends counts.
    TimeEar(TimeGroup group, bool clock_is_set);

    void hear(double time, std::span<const float> samples);  // time is our clock's, UTC
    const TimeHeard& heard() const { return heard_; }

private:
    struct Station {
        const char* name;
        Pulses pulses;
        double early_s;    // so much ahead of UTC it sends
        uint64_t minutes;  // of the hour that begin with a mark for UTC, the lowest bit for minute 0
    };
    static const std::vector<Station>& stations(TimeGroup group);
    struct Said {
        double heard_s, ahead_s;
    };
    struct Listening {
        const Station* station;
        std::optional<MinuteMark> marks;
        double begun_s = 0;
        std::vector<Said> said;
    };

    void look();
    void look_at(Listening& l);
    void read_minute();
    double clock_at(double s) const;  // our clock's time at this second of the sound
    void answer(const char* name, double ahead_s);

    TimeGroup group_;
    bool clock_is_set_;
    TimeHeard heard_;
    std::vector<float> first_;  // seconds, to see how clear it is
    double time_ = 0;           // of the first sample
    double drift_s_ = 0;        // our clock against the sound's, by now
    int64_t samples_ = 0, looked_ = 0;
    std::vector<Listening> all_;

    // WWV's code
    std::optional<TimeCode> code_;
    std::optional<double> minute_;                       // where one begins in the sound, in seconds
    std::map<int, std::optional<std::time_t>> minutes_;  // read each by itself, from the first one on
    double base_ = 0;
    WwvDate date_;
};
}  // namespace ox::digital
