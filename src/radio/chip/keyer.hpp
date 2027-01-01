#pragma once
// The only code that can make the radio transmit: it alone makes a Press, and everything it can press is
// private to Sending, which answers the Send door and nothing else. So nobody who looks, listens or changes a
// setting can get here, and any code that tries doesn't compile.
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "common/morse.hpp"
#include "link.hpp"

namespace ox {
class Sending;
}

namespace ox::chip {
class Keyer {
public:
    // A press comes off by itself when this long has passed without hold(), even when the service hangs.
    static constexpr Millis longest_silence{1000};

    Keyer(Loop& loop, Link& link, Pins& pins);
    ~Keyer() { let_go(); }
    Keyer(const Keyer&) = delete;
    Keyer& operator=(const Keyer&) = delete;

    void let_go();
    // For every news from the link: Morse begins when the chip has everything.
    void chip_says(const Link::Status& status);
    bool failed() const { return failed_; }  // the last press could not be put on the chip

private:
    friend class ox::Sending;
    void microphone() { press(Press(Press::Kind::mic)); }
    void linux_sound() { press(Press(Press::Kind::linux_sound)); }
    void tune_atu() { press(Press(Press::Kind::tune)); }
    // Calls fn on the loop with the number of steps begun, and once more with one more than there are when
    // the last rest is over.
    void morse(std::vector<MorseStep> steps, std::function<void(size_t)> fn);
    void hold();

    void press(const Press& press);
    void key(std::vector<MorseStep> steps, uint64_t number);
    bool rest_until(Clock::time_point time, bool down);
    void end_thread();

    Loop& loop_;
    Link& link_;
    Pins& pins_;
    const Press morse_{Press::Kind::morse};
    uint64_t number_ = 0;
    bool failed_ = false;
    std::vector<MorseStep> steps_;  // waiting for the chip to be ready
    std::function<void(size_t)> on_step_;

    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    Clock::time_point until_;
};
}  // namespace ox::chip
