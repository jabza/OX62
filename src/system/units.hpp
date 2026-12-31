#pragma once
// systemd: starting and stopping other programs, and the radio itself.
#include <string>

#include "remote.hpp"

namespace ox::system {
class Units {
public:
    // System is one of the first to stop. When it's still there after patience, nothing is happening.
    explicit Units(Bus& bus, Millis patience = Millis(8000))
        : systemd_(bus, "org.freedesktop.systemd1"), patience_(patience) {}
    ~Units() { systemd_.bus().loop().cancel(still_there_); }

    using Done = std::function<void(bool ok)>;
    // done comes once systemd has started or stopped it, or said no.
    void start(const std::string& unit, Done done = {}) { job("StartUnit", unit, std::move(done)); }
    void stop(const std::string& unit, Done done = {}) { job("StopUnit", unit, std::move(done)); }
    void restart(const std::string& unit, Done done = {}) { job("RestartUnit", unit, std::move(done)); }

    // Everything stops in the right order, and saves what it has. When systemd doesn't get to that, it ends
    // everything at once.
    void power_off() { go_down("poweroff.target", "PowerOff"); }
    void reboot() { go_down("reboot.target", "Reboot"); }

private:
    void job(const std::string& what, const std::string& unit, Done done);
    void go_down(const std::string& target, const std::string& at_once);

    Remote systemd_;
    const Millis patience_;
    Loop::Id still_there_ = 0;
    std::map<std::string, Done> waiting_;  // by job
    bool listening_ = false;
};
}  // namespace ox::system
