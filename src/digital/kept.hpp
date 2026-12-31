#pragma once
// What Digital modes remembers for good: the last mode, each mode's mark and band, the power, the wording of
// the messages, the contact that isn't saved yet. Settings keeps it, in one piece.
//
// Each part has names of its own, and nobody reads another's. The frame's are mode, kinds, bands, marks and
// watts.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::digital {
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
        return value_of(all_, name, std::move(otherwise));
    }
    // One of several under one name: the mark of a mode, the power of a group.
    template <class T>
    T get(const std::string& name, const std::string& which, T otherwise) const {
        return value_of(get(name, json::object()), which, std::move(otherwise));
    }
    // Written down two seconds later, as a knob changes it many times a second. What was set in the last two
    // seconds before the service ends is lost.
    void set(const std::string& name, json value);
    void set(const std::string& name, const std::string& which, json value);

private:
    template <class T>
    static T value_of(const json& all, const std::string& name, T otherwise) {
        const auto it = all.find(name);
        if (it == all.end()) return otherwise;
        try {
            return it->template get<T>();
        } catch (const json::exception&) {
            return otherwise;
        }
    }
    void read();
    void write();

    Loop& loop_;
    Client settings_;
    std::function<void()> ready_;
    json all_ = json::object();
    Loop::Id writing_ = 0;
};
}  // namespace ox::digital
