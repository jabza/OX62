#pragma once
// Sends "Q0ABC IO91 23" in WSPR: in the next turn, then in about one of so many, at random, so that no two
// stations are always on at the same time.
#include <functional>
#include <optional>
#include <random>
#include <string>

#include "digital/turn_clock.hpp"

namespace ox::digital {
// The message for a callsign, a grid square and a power. WSPR has no room for all of a callsign with a stroke
// and the grid square, so those take it in turns.
std::string beacon_text(const std::string& call, const std::string& grid, double watts, bool second);

class Beacon {
public:
    // send gets the turn. It's called shortly before that begins, so that the mark and the power are right.
    Beacon(Loop& loop, const Clock& clock, std::function<void(const Turn&)> send);
    ~Beacon() { stop(); }
    Beacon(const Beacon&) = delete;
    Beacon& operator=(const Beacon&) = delete;

    void start(int every, const Turn& now);  // or another every, while it runs
    void stop();
    void sent();  // the one it asked for: the next is chosen
    void missed(const Turn& now) { next(now.after(1)); }  // it was too late
    void cut();   // the radio went to another frequency, and what it asked for went with it
    void turn(const Turn& now);

    int every() const { return every_; }  // 0 while it doesn't send
    std::optional<double> next_time() const;

private:
    void next(const Turn& turn);
    Loop& loop_;
    const Clock& clock_;
    std::function<void(const Turn&)> send_;
    int every_ = 0;
    std::optional<Turn> next_;
    std::mt19937 dice_{std::random_device{}()};
    Loop::Id timer_ = 0;
};
}  // namespace ox::digital
