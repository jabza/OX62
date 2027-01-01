#pragma once
// A press of Start, until all of it is swept or something ends it: from one place to the next, with a reading
// at each.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "carrier.hpp"
#include "places.hpp"
#include "reading.hpp"
#include "verdict.hpp"

namespace ox::antenna {
struct Swept {
    Stretch stretch;
    Sweep sweep;
};

class Sweeping {
public:
    struct Plan {
        std::vector<Stretch> stretches;
        std::vector<std::vector<int64_t>> points;  // for each of them, at least one
        bool all_bands = false;
        bool repeat = false;  // sweeps again and again until somebody stops it
    };
    // Why it ended. Empty when all of it was swept.
    struct Ended {
        std::string by;   // you, no_power, no_readings or other
        std::string why;  // a sentence for a person, but for who pressed Stop
        int64_t hz = 0;   // where, with no_power
    };

    // changed: there is another reading, or it has begun or ended. swept: a whole sweep is there.
    Sweeping(Bus& bus, const Pace& pace, std::function<void()> changed,
             std::function<void(const std::vector<Swept>&)> swept);
    ~Sweeping();
    Sweeping(const Sweeping&) = delete;
    Sweeping& operator=(const Sweeping&) = delete;

    void start(Plan plan, const Carrier::For& whom);
    void stop(const Ended& how);
    void repeat(bool on) { plan_.repeat = on; }

    void radio_says(const json& state);
    void chip_says(bool answers) { chip_answers_ = answers; }

    bool going_on() const { return goes_on_; }
    bool busy() const { return goes_on_ || carrier_.busy(); }  // until the radio is as it was before
    const Ended& ended() const { return ended_; }              // the last one
    const std::vector<Swept>& now() const { return now_; }     // so far, and nothing when it doesn't go on
    // Where it is.
    const Stretch& stretch() const { return plan_.stretches[at_]; }
    int64_t hz() const { return plan_.points[at_][point_]; }
    size_t number() const { return at_ + 1; }
    size_t of() const { return plan_.stretches.size(); }
    int left_s() const;

private:
    using Clock = std::chrono::steady_clock;
    void from_the_first();
    void arrived();
    void meter(const json& m);
    void look_at_the_time();
    void next(std::optional<double> swr);
    void whole();

    Loop& loop_;
    const Pace pace_;
    std::function<void()> changed_;
    std::function<void(const std::vector<Swept>&)> swept_;
    Client radio_;
    Carrier carrier_;

    Plan plan_;
    double watts_ = 1;
    bool goes_on_ = false, chip_answers_ = true;
    Ended ended_;
    std::vector<Swept> now_;
    size_t at_ = 0, point_ = 0;
    std::optional<Reading> reading_;
    std::optional<Clock::time_point> began_;
    Clock::time_point heard_;
    int too_strong_ = 0;  // readings in a row
    int no_match_ = 0;    // sweeps in a row
    Loop::Id tick_ = 0;
};
}  // namespace ox::antenna
