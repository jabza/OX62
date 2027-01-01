#pragma once
// What the services say that more than one part of the screen needs, always the newest.
#include <algorithm>
#include <limits>

#include "services.hpp"
#include "words.hpp"

namespace ox {
struct Strength {  // of what is received
    double dbm, peak_dbm;
};
inline Strength strength_of(const Look& meter) {  // not a number: nobody knows
    const double dbm = meter.get("dbm", std::numeric_limits<double>::quiet_NaN());
    return {dbm, meter.get("peak_dbm", dbm)};
}

struct Known {
    Known(Services& services, const std::function<void()>& changed, const std::function<void()>& metered)
        : radio(services, "Radio", "state", changed),
          meter(services, "Radio", "meter", metered),
          power(services, "Radio", "power", changed),
          chip(services, "Radio", "chip", changed),
          wr12(services, "Radio", "wr12", changed),
          here(services, "Stations", "here", changed),
          place(services, "Stations", "place", changed),
          network(services, "System", "network", changed),
          bluetooth(services, "System", "bluetooth", changed),
          gps(services, "System", "gps", changed),
          clock(services, "System", "clock",
                [this, changed] {
                    live_in(clock.get("zone", ""));
                    changed();
                }),
          sleep(services, "System", "sleep", changed),
          mcp(services, "Mcp", "state", changed),
          updates(services, "System", "updates", changed),
          sound(services, "Sound", "state", changed),
          reading(services, "Morse", "reading", changed),
          memories(services, "Settings", "memories", changed) {}

    Look radio, meter, power, chip, wr12, here, place, network, bluetooth, gps, clock, sleep, mcp, updates,
        sound, reading, memories;

    // A newer OX62: Settings has a dot for it.
    bool new_version() const { return updates["ready"].is_object() || !updates.get("restart", "").empty(); }
    bool sending() const { return radio["sending"].is_object() || radio.get("on_air", false); }
    int region() const { return place.get("region", 1); }
    // The station or memory the radio is tuned to, by its name, or nothing. A memory that was saved without a
    // name is called "14.200 USB", and that stands on the screen already.
    std::string name_here() const {
        const std::string name = here.get("name", ""),
                          usual = mhz(here.get("hz", 0.)) + " " + mode_words(here.get("mode", ""));
        return here.get("kind", "band") == "band" || name == usual ? "" : name;
    }
    bool on_battery() const { return power.known() && !power.get("plugged_in", false); }
    // What it sends with: what was chosen, up to the limit in Settings and to what the battery gives.
    static constexpr double most_on_battery = 5;
    double most_watts(const Services& services) const {
        const double limit = std::clamp(services.setting("transmit.max_watts", 8.), .1, 8.);
        return on_battery() ? std::min(limit, most_on_battery) : limit;
    }
    double watts(const Services& services) const {
        return std::min(services.setting("transmit.watts", 5.), most_watts(services));
    }
    std::string address() const {  // where a browser finds the radio, by the name it was given
        const std::string name = network.get("radio_name", "");
        return (name.empty() ? "x6200" : name) + ".local";
    }
};

// What a button that steps through the AGC speeds makes of the one it is now.
inline const char* next_agc(const std::string& now) {
    return now == "auto" ? "slow" : now == "slow" ? "fast" : now == "fast" ? "off" : "auto";
}
}  // namespace ox
