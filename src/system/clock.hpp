#pragma once
// The radio's clock: who set it, which of them counts, and the time where you are.
//
// The internet comes first, then a GPS, then the phone or computer that has the web page open. Setting it by
// hand or from a time station always works, and lasts until a better one comes along.
#include <functional>
#include <optional>
#include <string>

#include "common/settings.hpp"
#include "kept.hpp"
#include "screen.hpp"
#include "units.hpp"

namespace ox::system {
// Sets Linux's clock and the clock chip, which keeps the time while the radio is off. Does nothing under
// OX62_ROOT.
void set_clock(double unix_time);
double clock_now();

class Clock {
public:
    Clock(Bus& bus, Settings& settings, Kept& kept, Units& units, Screen& screen,
          std::function<void()> changed, std::function<void(double)> set = set_clock);

    json status() const;
    // The time zone the grid square is in.
    void set_zone_here(const std::string& zone);

    void by_hand(const json& args);  // {date: "2026-12-31"} or {time: "14:05"}, where you are
    void from_phone(double unix_ms, double round_trip_ms);
    void from_gps(double ahead_s);  // how far the GPS is ahead of us
    void from_radio();              // has Digital modes listen to a time station
    void stop_radio();

private:
    void follow_internet();
    void look_at_internet();
    void apply_zone();
    void on_station(const json& state);
    void was_set(const std::string& by, double when);
    bool fresh(const std::string& by, double seconds) const;

    Loop& loop_;
    Settings& settings_;
    Kept& kept_;
    Units& units_;
    Screen& screen_;
    std::function<void()> changed_;
    std::function<void(double)> set_;
    Client digital_;
    std::string by_;  // "internet", "gps", "phone", "radio", "hand", "chip", or empty while nothing has
    double when_ = 0;
    double synced_ = 0;  // when the internet last did, as its file says
    std::string server_;
    std::optional<bool> automatic_;
    int offset_s_ = 0;
    Progress progress_;
};
}  // namespace ox::system
