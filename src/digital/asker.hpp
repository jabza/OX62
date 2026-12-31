#pragma once
// Who pressed what sends, or will. All of it ends when they are gone: when the program that asked ends, or,
// for a web page, as soon as that page isn't in control of the radio any more.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::digital {
class Asker {
public:
    // gone is called with why: a sentence.
    Asker(Service& service, std::function<void(const std::string&)> gone);

    // From now on it's them. user and name in args are for whom a service asks (docs/services.md, Radio). It
    // refuses MCP, a page that isn't in control, and anybody while it's somebody else.
    void is(const json& args, const Caller& caller);
    void nobody();
    bool anybody() const { return watch_ != nullptr; }
    void radio_says(const json& state);

    const std::string& user() const { return user_; }
    const std::string& name() const { return name_; }  // the device on the web page, or empty

private:
    bool in_control(const std::string& user, const std::string& name) const;

    Service& service_;
    std::function<void(const std::string&)> gone_;
    std::string user_, name_;
    json control_;
    Bus::Watch watch_;
};
}  // namespace ox::digital
