#pragma once
// What Antenna check remembers for good, which Settings keeps for it in one piece.
#include <functional>

#include "common/bus.hpp"

namespace ox::antenna {
class Kept {
public:
    // known is called once, with what was there: null the first time.
    Kept(Bus& bus, std::function<void(const json&)> known);
    ~Kept();
    Kept(const Kept&) = delete;
    Kept& operator=(const Kept&) = delete;

    // Written down two seconds later, as a knob changes it many times a second. Only once it's known.
    void set(json all);

private:
    void write();

    Loop& loop_;
    Client settings_;
    std::function<void(const json&)> known_;
    json all_;
    Loop::Id writing_ = 0;
};
}  // namespace ox::antenna
