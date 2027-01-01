#pragma once
// Headphones and keyboards, over BlueZ.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "agent.hpp"
#include "common/settings.hpp"
#include "remote.hpp"
#include "screen.hpp"
#include "units.hpp"

namespace ox::system {
struct BluetoothTimes {
    Millis find{30'000};
    Millis pair{60'000};
    Millis power{30'000};  // before an adapter that stays off is asked again
};

class Bluetooth {
public:
    Bluetooth(Bus& bus, Settings& settings, Units& units, Screen& screen, std::function<void()> changed,
              BluetoothTimes times = {});

    json status() const;
    void find();
    bool is_keyboard(const std::string& id) const;
    void pair(const std::string& id);
    void connect(const std::string& id, bool on);
    void remove(const std::string& id);
    void stop();  // looking, or pairing

private:
    void turn(bool on);
    void look();
    void power(const std::string& path, bool on);
    void connect_known();
    void finish(bool ok, const std::string& words);
    void after_pairing(const std::string& path);
    std::string adapter() const;                      // BlueZ's name for the one in use
    std::string device(const std::string& id) const;  // likewise; refuses one it doesn't know
    std::vector<std::string> devices() const;
    int on_agent_call(const std::string& member, const json& values, sd_bus_message* call,
                      sd_bus_error* error);
    void show_code(const std::string& code);

    Loop& loop_;
    Settings& settings_;
    Units& units_;
    Screen& screen_;
    std::function<void()> changed_;
    BluetoothTimes times_;
    Mirror mirror_;
    Agent agent_;
    Progress progress_;
    bool on_ = false, registered_ = false, code_shown_ = false;
    std::map<std::string, bool> asked_;  // adapters we want on or off that aren't yet
    std::vector<std::string> tried_;     // known devices we have called since Bluetooth came on
    std::string pairing_;                // the device's path
    Loop::Id timer_ = 0, power_timer_ = 0;
};
}  // namespace ox::system
