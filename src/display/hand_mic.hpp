#pragma once
// The keys on the hand microphone. They reach Linux only through the radio chip, so Radio tells of them. Its
// talk button goes to the chip directly and never comes here.
#include "keys.hpp"
#include "memory_steps.hpp"

namespace ox {
class Display;

class HandMic {
public:
    explicit HandMic(Display& display);
    bool has_hold(Key key) const;
    // What F1 to F3 and the up and down keys do, as the settings under Mic buttons say, and MODE and V/M.
    // False for any other key.
    bool press(const Press& press);
    void not_typed();  // nobody wanted this number, so it goes to the band that's printed on it
    bool pressed() const { return !down_.empty(); }  // one of its keys, now

private:
    void heard();
    void do_job(const std::string& job, const Press& press);
    void step(int by);
    void next_mode();

    Display& display_;
    Look key_;
    MemorySteps memories_;
    std::string down_;
};
}  // namespace ox
