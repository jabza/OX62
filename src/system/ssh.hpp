#pragma once
// SSH for developers: off at every start, and with a new password each time it is turned on.
#include <functional>

#include "screen.hpp"
#include "units.hpp"

namespace ox::system {
class Ssh {
public:
    Ssh(Units& units, Screen& screen, std::function<void()> changed)
        : units_(units), screen_(screen), changed_(std::move(changed)) {}
    bool on() const { return on_; }
    bool root() const { return root_; }
    void turn(bool on, const std::string& address);
    // Lets root log in as well, with the same password, until SSH is turned off.
    void let_root_in(bool on, const std::string& address);
    // The password only ever goes to the radio's own screen, for whoever stands in front of it.
    void show(const std::string& address);

private:
    void started(bool ok, const std::string& address);

    Units& units_;
    Screen& screen_;
    std::function<void()> changed_;
    bool on_ = false, root_ = false;
};
}  // namespace ox::system
