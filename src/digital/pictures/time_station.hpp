#pragma once
// The mode time_station: finds a time station and says how far the clock is out. For System's "Set the clock
// from the radio".
//
// It listens 5 seconds on each frequency and stays on the clearest, for 6 minutes at most. Whatever happens,
// one that has begun ends with the step "done" or "failed", because System waits for that.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "digital/digital.hpp"
#include "time_ear.hpp"

namespace ox::digital {
class TimeStation {
public:
    TimeStation(Digital& digital, std::function<void(const json&)> changed);
    ~TimeStation();
    TimeStation(const TimeStation&) = delete;
    TimeStation& operator=(const TimeStation&) = delete;

    void start(const Caller& caller);
    void stop();
    const json& now() const { return now_; }  // null: it wasn't begun

    std::unique_ptr<Reader> reader(const Start& start);
    void closed();  // the mode ends, whoever ended it

private:
    struct Place {
        TimeGroup group;
        int64_t carrier_hz;
        double clear_db = -100;
    };
    class Ears;

    void go_to(size_t place);
    void heard(int64_t dial, const TimeHeard& what);
    void next_place();
    void stay();
    void tick();
    void end(const json& last);
    void fail(const std::string& words);
    void say(const json& now);
    TimeGroup group_at(int64_t dial) const;

    Digital& digital_;
    std::function<void(const json&)> changed_;
    json now_;
    bool running_ = false, choosing_ = false, clock_is_set_ = true;
    std::vector<Place> places_;
    size_t at_ = 0;
    double came_ = 0;      // when sound was last heard, on a clock that nobody sets
    double listened_ = 0;  // seconds, on the places before this one
    double most_s_ = 0;
    TimeHeard heard_;
    Loop::Id ticking_ = 0;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::digital
