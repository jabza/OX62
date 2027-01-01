#pragma once
// What the Morse app remembers for good: the levels and scores of the lessons, and a contact that isn't saved
// yet. Settings keeps it, in one piece.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::morse {
class Kept {
public:
    // ready is called once, when it's known.
    Kept(Bus& bus, std::function<void()> ready);
    ~Kept() { loop_.cancel(writing_); }
    Kept(const Kept&) = delete;
    Kept& operator=(const Kept&) = delete;

    json get(const std::string& name) const { return all_.value(name, json()); }
    // Written down at once, so that an empty battery costs one try of a lesson and not an evening of them.
    void set(const std::string& name, json value);

private:
    void read();
    void write();
    void write_in(Millis time);

    Loop& loop_;
    Client settings_;
    std::function<void()> ready_;
    json all_ = json::object();
    Loop::Id writing_ = 0;
};
}  // namespace ox::morse
