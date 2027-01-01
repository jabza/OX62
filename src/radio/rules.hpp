#pragma once
// Whether the radio may transmit here and now, and with how much. Plain functions, so every rule can be tried
// alone. Sending asks them before it starts and as long as it lasts; the chip's own table of bands and its
// power follow them too, for what the chip keys without asking Linux: the hand microphone, VOX and the KEY
// jack.
#include <optional>
#include <span>
#include <string>

#include "chip/calibration.hpp"
#include "common/bands.hpp"
#include "common/loop.hpp"

namespace ox::radio {
struct Situation {
    bool other_radio = false;   // the chip isn't an X6200's
    bool rx_only = true;        // also while the settings aren't known yet
    bool anywhere = false;      // TX allowed
    bool receive_only = false;  // a borrower said that nothing may send
    bool trainer = false;       // the key only sounds its tone
    // The sentence that says why a WR12 may be between the transmitter and the antenna, or null when none is.
    const char* wr12 = nullptr;
    int64_t hz = 0;       // where it would transmit, as shown
    int64_t chip_hz = 0;  // and what the chip is tuned to for that
    bool transverter = false;
    Mode mode = Mode::usb;

    // The key in the KEY jack makes a tone and nothing else.
    bool tone_only() const { return group_of(mode) == Group::morse && (trainer || receive_only); }
    // Nothing may send, whoever keys it and wherever, so the chip is shut altogether.
    bool shut() const { return rx_only || wr12; }
};

// The X6100 looks much the same, but its chip wants other settings, and says 1.1.something. An X6200's
// says 1.0.something. Empty: it couldn't be read.
bool of_another_radio(const std::string& firmware);

// The sentence that says why nothing may be sent, or nothing when it may.
std::optional<std::string> why_not(const Situation& s);

// What the chip's own table of bands should say. factory is how Xiegu set it, ranges where its bands are.
chip::BandTable band_table(const Situation& s, const chip::BandSwitches& factory,
                           std::span<const Range> ranges);

struct Power {
    double wanted = 0;                  // the setting, or what a program asked for
    double max = 8, digital_max = 8;    // the limits in Settings
    bool digital = false;               // sending without a pause
    std::optional<double> transverter;  // the most its box takes
    std::optional<double> protection;   // while the antenna doesn't match
    bool hot = false;                   // the transmitter says that it is
    bool on_battery = false;
};
double watts(const Situation& s, const Power& p);

// Whether going from one to the other keeps the filters and the antenna's tuning: on the air it may move
// within a band and no further.
bool same_band(int64_t a_hz, int64_t b_hz);

// How long a transmission may go on, for somebody on the web page or not. 0 is what nobody asked for.
struct Limits {
    std::optional<Millis> hold;  // without a renewal. Only the tuner has none: there Radio does the work
    std::optional<Millis> most;  // altogether
};
Limits limits(bool from_web, bool by_web_server, int hold_ms, double at_most_s, bool tuner = false);
}  // namespace ox::radio
