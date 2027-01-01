#pragma once
// What this service remembers for good: what to scan, the level, the wait, CB's plan, channel and modes, and
// the noise that was kept. Settings keeps it, in one piece.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::scanner {
class Kept {
public:
    // ready is called once, when it's known. Before that get() gives what it's given.
    Kept(Bus& bus, std::function<void()> ready);
    ~Kept();
    Kept(const Kept&) = delete;
    Kept& operator=(const Kept&) = delete;

    // Something of another type than expected counts as not there.
    template <class T>
    T get(const std::string& name, T otherwise) const {
        const auto it = all_.find(name);
        if (it == all_.end()) return otherwise;
        try {
            return it->template get<T>();
        } catch (const json::exception&) {
            return otherwise;
        }
    }
    // Written down two seconds later, as a knob changes it many times a second.
    void set(const std::string& name, json value);

private:
    void read();
    void write();

    Loop& loop_;
    Client settings_;
    std::function<void()> ready_;
    json all_ = json::object();
    Loop::Id writing_ = 0;
};
}  // namespace ox::scanner
