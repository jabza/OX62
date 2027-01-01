#pragma once
// Check bands: the radio listens for FT8 on one band after the other, two turns on each, so that both sides
// of a conversation are heard. Digital reads it, and writes whom it hears into the Logbook, where You counts
// them.
//
// Digital needs a moment after a turn's end to read it, and forgets the turn when the radio is turned before
// that. So the radio goes on to the next band once it has finished, between 1 and 2.5 seconds after the
// turn's end: FT8 can still be read when the beginning is missing.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../borrow.hpp"
#include "common/bus.hpp"

namespace ox::online::bands {
class Check {
public:
    // changed: the next band. ended: with why it ended early, a sentence, or empty when it has finished. Then
    // this is of no use any more, and may be deleted from in there.
    Check(Online& online, std::function<void()> changed, std::function<void(const std::string& why)> ended);
    ~Check();
    Check(const Check&) = delete;
    Check& operator=(const Check&) = delete;

    json state() const;  // {band, number, of, ends_time}

private:
    struct Place {
        std::string band;
        int64_t hz;
    };
    void begin(const json& places);
    void there();
    void digital_says(const json& state);
    void go_on();
    void end(const std::string& why);
    double turn_ends() const;  // of the last turn on this band
    void at(double utc);

    Online& online_;
    Client digital_;
    std::function<void()> changed_;
    std::function<void(const std::string&)> ended_;
    std::unique_ptr<Borrow> borrow_;
    std::vector<Place> places_;
    size_t now_ = 0;
    double first_turn_ = 0;  // UTC
    bool asked_ = false, opened_ = false, reading_ = false, ended_already_ = false;
    Loop::Id timer_ = 0;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::online::bands
