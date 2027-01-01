#pragma once
// Hear beacons: the radio goes from one of the beacons' frequencies to the next, in Morse mode. The speaker
// stays on. Scoring isn't done here, as it counts just the same when a person, or MCP, tunes to one of them.
#include <functional>
#include <memory>

#include "../borrow.hpp"

namespace ox::online::bands {
class Listening {
public:
    // moved: the radio is about to be turned. ended: with why, a sentence. This may be deleted from in there.
    Listening(Online& online, int choice, std::function<void()> moved,
              std::function<void(const std::string& why)> ended);
    ~Listening();
    Listening(const Listening&) = delete;
    Listening& operator=(const Listening&) = delete;

    void choose(int band);    // -1: all in turn
    void follow(int beacon);  // -1: none
    int choice() const { return choice_; }
    int following() const { return follow_; }

private:
    void look();

    Online& online_;
    int choice_, follow_ = -1, band_;
    std::function<void()> moved_;
    std::unique_ptr<Borrow> borrow_;
    Loop::Id timer_ = 0;
};
}  // namespace ox::online::bands
