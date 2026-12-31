#pragma once
// Which place in PipeWire leads to which. PipeWire breaks every wire made here when this program ends,
// however it ends, so nothing can stay connected to the radio chip by accident.
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "common/loop.hpp"

namespace ox {
struct Wire {
    std::string from, to;  // names of places
    auto operator<=>(const Wire&) const = default;
};

class Wires {
public:
    // changed is called when a place, or something that plays or listens, comes or goes.
    Wires(Loop& loop, std::function<void()> changed);
    ~Wires();
    Wires(const Wires&) = delete;
    Wires& operator=(const Wires&) = delete;

    // Exactly these from now on. Ones that can't be made yet are made as soon as both places are there.
    void set(const std::set<Wire>& wires);
    bool connected(const Wire& wire) const;
    // Calls fn once nothing can come through the wires that set() took away any more.
    void when_gone(std::function<void()> fn);

    // A headset's place to play to, or its microphone. Empty when there is none.
    std::string headset() const;
    std::string headset_mic() const;
    bool played_to(const std::string& place) const;
    // By another program than this one.
    bool listened_to(const std::string& place) const;
    // For a headset: PipeWire's own volume, 0 to 1.
    void set_volume(const std::string& place, double volume);

private:
    struct Inside;
    std::unique_ptr<Inside> in_;
};
}  // namespace ox
