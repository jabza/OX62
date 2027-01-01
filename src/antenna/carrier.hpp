#pragma once
// The signal: a plain carrier of about one watt that goes from place to place. This is the only file here
// that borrows the radio, moves it or asks it to send (tests/borders_test.sh looks for that). Radio looks at
// every rule again each time.
//
// The radio sends only while this renews it, five times a second, from the loop that does all the work. So
// when this program freezes or dies it's off the air within a second, and Radio puts everything back that was
// borrowed.
#include <chrono>
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::antenna {
class Carrier {
public:
    // there: the signal is on the air at the place it was sent to. lost: it ended by itself, with why, a
    // sentence; it never comes back before somebody presses Start again. free: the radio is as it was before.
    Carrier(Bus& bus, Millis pause, std::function<void()> there, std::function<void(const std::string&)> lost,
            std::function<void()> free);
    ~Carrier();
    Carrier(const Carrier&) = delete;
    Carrier& operator=(const Carrier&) = delete;

    struct For {
        std::string user, name;  // who asked, which Radio wants to know
        bool on_the_page = false;
        double watts = 1;
    };
    // Borrows the radio, takes the antenna tuner out of the way, and then sends at hz.
    void begin(const For& whom, int64_t hz);
    // Only once it's there. Without a break the signal stays on while it moves, and with one it goes off, the
    // filters change, and it comes on again.
    void go(int64_t hz, bool without_a_break);
    void leave();  // ends it, now or at any other moment

    void radio_says(const json& state);  // null while Radio is away

    bool busy() const { return step_ != Step::nothing; }  // until the radio is as it was before

private:
    using Clock = std::chrono::steady_clock;
    enum class Step { nothing, borrowing, ending_the_last, moving, resting, asked, on_air, leaving };

    void borrow();
    void tune();
    void ask();
    void hold();
    void look();
    bool is_quiet() const;
    bool is_ours(const json& sending) const;
    bool somebody_else() const;
    void to(Step step);
    void let_go();
    void give_back();
    void lose(const std::string& why);

    Loop& loop_;
    const Millis pause_;
    std::function<void()> there_, free_;
    std::function<void(const std::string&)> lost_;
    Client radio_;

    Step step_ = Step::nothing;
    Clock::time_point since_, held_, quiet_since_;
    For whom_;
    int64_t hz_ = 0, from_hz_ = 0;  // where it has to be, and where it was before, or 0
    json state_, stopped_;
    json id_, last_id_;   // what Radio calls this transmission, or null, and the last one
    bool has_ = false;    // the radio is borrowed
    bool tuned_ = false;  // it has answered that it's there
    bool seen_ = false;   // and has said so to everybody
    bool begun_ = false;  // it has said to everybody that it's sending for us
    int turn_ = 0;        // answers to what was asked before are too late
    int unanswered_ = 0;  // borrow and start, whose late answers have to be undone
    Loop::Id tick_ = 0;
};
}  // namespace ox::antenna
