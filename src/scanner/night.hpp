#pragma once
// A watch while it runs: which frequency it listens to now, what it makes of what it hears, and when it
// records. It knows no radio and no clock, so the tests run a whole night in a second.
//
// It takes turns, a second each, and stays where somebody is on air until that has been quiet for five
// seconds. A station that doesn't end is left to itself after its recording, and looked at once a minute, so
// that it doesn't keep the others waiting.
#include <optional>
#include <string>
#include <vector>

#include "engine.hpp"
#include "watch_store.hpp"

namespace ox::scanner {
struct Moment {
    Ms ms = 0;        // only ever goes on
    int64_t utc = 0;  // seconds, and somebody may set the clock
};

// What a watch does to the radio and to Sound.
class WatchHands {
public:
    virtual ~WatchHands() = default;
    virtual void tune(const WatchRow& row) = 0;
    // file is its name in the watch's folder. before_s is how much of what was just heard comes first.
    virtual void record(const std::string& file, double seconds, double before_s) = 0;
    virtual void record_stop() = 0;
};

class Night {
public:
    static constexpr size_t most_rows = 20;

    // groups: see Engine. The store's running watch is this one.
    Night(WatchStore& store, WatchHands& hands, std::vector<std::string> groups, Moment now);

    // A reading on the frequency it tuned to last. quiet_dbm is what the spectrum says that the meter would
    // say with nobody there, when it's known.
    void reading(Moment now, double dbm, std::optional<double> quiet_dbm);
    void tick(Moment now);  // a few times a second
    // The radio is gone for a while, and then it's there again.
    void pause(Moment now);
    void go_on(Moment now);
    // It's over. What was going on is written down.
    void stop(Moment now);

    size_t at() const { return at_; }
    bool on_air() const { return staying_; }
    bool recording() const { return recording_; }
    // Sound refused the recording that it was asked for last.
    void not_recorded(Moment now);

private:
    struct Row {
        int looks = 0;                  // so far, as far as it matters: up to three
        bool always = false;            // on air at the first three looks
        bool lasts = false;             // on air, and not waited for
        Ms due = 0;                     // not before this
        std::optional<WatchMark> mark;  // while it's on air
        Ms began = 0, last_on = 0;
    };
    Row& here() { return rows_[at_]; }
    bool alone() const { return rows_.size() == 1; }
    std::optional<double> level() const;
    bool hears() const;
    bool still_hears() const;
    void turn(size_t row, Moment now);
    void next(Moment now);
    void begins(Moment now);
    void still_on(Moment now, double dbm);
    void ends(Moment now);
    void leave(Moment now);
    void write(Moment now);
    void look_is_over(Moment now);
    void may_record(Moment now);
    void stop_recording();
    void look_at_recording(Moment now);

    WatchStore& store_;
    WatchHands& hands_;
    Quiet quiet_, over_picture_;
    std::vector<Row> rows_;
    std::vector<double> last_;  // the newest readings of this look
    size_t at_ = 0;
    int number_ = 0;
    bool staying_ = false, idle_ = false, paused_ = false;
    Ms tuned_ = 0, room_checked_ = 0, written_ = 0, told_ = 0;
    double sum_ = 0;
    int readings_ = 0;
    std::vector<double> pictures_;  // what the newest ones say
    std::optional<double> from_picture_;
    bool recording_ = false;
    Ms stays_ = 0;  // at most this long on one, and that's how long a recording is
};
}  // namespace ox::scanner
