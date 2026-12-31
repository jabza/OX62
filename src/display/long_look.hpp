#pragma once
// A list that can be too long for one answer. It's asked for in parts of 200, one after the other. The first
// one is there at once; when something changes later, the rows stay as they were until all of the new ones
// are here.
#include <functional>
#include <string>

#include "services.hpp"

namespace ox {
class LongLook {
public:
    // The answer has its rows in the field `rows`, and in `total` how many there are. `from` is the argument
    // that says where a part begins.
    LongLook(Services& services, const std::string& service, std::string what, json args, std::string rows,
             std::string from, std::function<void()> changed);
    void again();  // for what the service doesn't tell by itself

    json take();  // always a list. It's yours: rows that are thousands aren't kept twice
    int total() const { return total_; }
    bool whole() const { return whole_; }  // they're all here

private:
    json part(int from) const;
    void ask(int from);
    void arrived();

    const json args_;
    const std::string rows_name_, from_name_;
    const std::function<void()> changed_;
    json rows_ = json::array(), coming_ = json::array();
    int total_ = 0, from_ = 0;
    bool whole_ = false, shown_ = false;
    Look look_;
};
}  // namespace ox
