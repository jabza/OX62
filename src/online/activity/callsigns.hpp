#pragma once
// Which country callsigns belong to, asked of Stations and remembered. There are a few hundred at a time, and
// the same ones again a minute later.
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "common/bus.hpp"
#include "common/geo.hpp"

namespace ox::online::activity {
struct Owner {
    std::string country, iso, continent;  // "Germany", "DE", "EU". All empty when nobody knows it
    std::optional<Position> middle;
};

class Callsigns {
public:
    // changed is called when more is known.
    Callsigns(Bus& bus, std::function<void()> changed);

    // What is known of it now. Null: it's asked for, so there will be more soon.
    const Owner* find(const std::string& call);

private:
    void ask();
    Client stations_;
    std::function<void()> changed_;
    std::map<std::string, Owner> known_;
    std::set<std::string> wanted_;
    bool asking_ = false, there_ = false;
};
}  // namespace ox::online::activity
