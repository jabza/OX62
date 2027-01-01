#pragma once
// Who pressed Start. The sweep ends when they are gone: when the program that asked ends, or, for a web page,
// as soon as that page isn't in control of the radio any more, also while nothing is on the air.
#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::antenna {
class Asker {
public:
    // gone is called with why: a sentence.
    Asker(Service& service, std::function<void(const std::string&)> gone);

    // From now on it's them. user and name in args are for whom Display asks (docs/services.md, Radio).
    // Refuses whoever may not send, and a page that isn't in control.
    void is(const json& args, const Caller& caller);
    void nobody();
    void radio_says(const json& state);

    bool anybody() const { return watch_ != nullptr; }
    bool on_the_page() const { return from_page(user_, name_); }
    const std::string& user() const { return user_; }
    const std::string& name() const { return name_; }  // the device on the web page, or empty

private:
    static bool from_page(const std::string& user, const std::string& name);
    bool in_control(const std::string& user, const std::string& name) const;

    Service& service_;
    std::function<void(const std::string&)> gone_;
    std::string user_, name_;
    json control_;
    Bus::Watch watch_;
};
}  // namespace ox::antenna
