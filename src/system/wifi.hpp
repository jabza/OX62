#pragma once
// Joining and forgetting Wi-Fi networks, with a password or the button on the router (WPS).
#include <chrono>
#include <memory>
#include <optional>
#include <string>

#include "agent.hpp"
#include "networks.hpp"
#include "screen.hpp"

namespace ox::system {
struct WifiTimes {
    Millis one_try{20'000};
    Millis button{120'000};      // how long to look for a router whose button was pressed
    Millis button_scan{8'000};   // between one look and the next
    Millis button_join{45'000};  // from there until it's joined
    Millis button_sure{1'000};   // how long a second one has to show up, before the first is joined
};

class Wifi {
public:
    // changed: something for the list or the progress is different.
    Wifi(Networks& networks, Screen& screen, std::function<void()> changed, WifiTimes times = {});
    ~Wifi();

    json list() const;  // [{name, bars, locked, saved, joined, joining}], what's joined and saved first
    const Progress& progress() const { return progress_; }

    void scan();
    void join(const std::string& name, const std::string& password, bool hidden);
    void press_button();
    void stop();
    void forget(const std::string& name);

    // The IPv4 part that new profiles get: see address.hpp.
    void set_address(json ipv4) { ipv4_ = std::move(ipv4); }

private:
    struct Join;
    void look();
    void look_for_button(bool sure = false);
    void start(std::unique_ptr<Join> join);
    void try_join();
    void on_started(uint64_t number, const Reply& r);
    void too_slow();
    void failed(const std::string& words);
    void joined();
    void keep_new_profile();
    void finish(bool ok, const std::string& words);
    std::vector<std::string> saved(const std::string& name) const;
    const AccessPoint* strongest(const std::vector<AccessPoint>& all, const std::string& name) const;
    int on_agent_call(const std::string& member, const json& values, sd_bus_message* call,
                      sd_bus_error* error);

    Networks& networks_;
    Screen& screen_;
    std::function<void()> changed_;
    WifiTimes times_;
    Progress progress_;
    json ipv4_;
    std::unique_ptr<Join> join_;
    uint64_t number_ = 0;  // of the latest try, so that an answer about an older one is known
    unsigned reason_ = 0;  // why the adapter last gave up

    std::chrono::steady_clock::time_point button_until_{};
    std::unique_ptr<Agent> agent_;
    Loop::Id button_timer_ = 0, sure_timer_ = 0;
};
}  // namespace ox::system
