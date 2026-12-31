#pragma once
// Bands, modes, times and callsigns in the words of a log, which are ADIF's, and what a person may give for
// them. What can't be is Refused with the sentence that the radio and the web page show.
#include <optional>
#include <string>

#include "common/bus.hpp"

namespace ox {
std::string capitals(std::string text);
std::string small(std::string text);

// The ham band as ADIF calls it, like "20m" or "70cm", or nothing outside of them.
std::string log_band(int64_t hz);
// A frequency in that band, to sort by, or 0 for a name that isn't a band.
int64_t band_start(const std::string& band);
// ADIF's MHz in Hz, or 0, and back: 14.285000, exact to the Hz.
int64_t hertz(const std::string& mhz);
std::string megahertz(int64_t hz);
// On 11m, the CB band, everybody has a name of their own choice and no callsign.
bool in_cb(int64_t hz);

struct Frequency {
    int64_t hz = 0;    // 0 when only the band is known
    std::string band;  // empty outside of them
};
// Out of `hz`, `freq` as a person writes it, or `band`. Nothing when none of them is given. In a contact 14
// is the band, as on paper.
std::optional<Frequency> given_frequency(const json& given, bool contact);

// "USB" for the radio's "usb-d", and anything else as it is, like "Olivia 8/250".
std::string log_mode(const std::string& mode);
// USB is SSB with USB as its submode, FT4 is one of the MFSK family, and so on.
struct AdifMode {
    std::string mode, submode;
};
AdifMode adif_mode(const std::string& name);  // of any name we or ADIF have for it
AdifMode given_mode(const json& name);        // and Refused when nobody has it
std::string mode_name(const std::string& mode, const std::string& submode);

bool is_callsign(const std::string& text);
// Capitals, or Refused when nobody can have such a callsign.
std::string check_call(const json& call);
// A callsign, or a name of 31 letters at most, like "Radio Habana Cuba".
std::string check_name(const json& call);
std::string check_grid(const json& grid);

// The date and time in ADIF's way, 20251231 and 120000, and back; nothing when it isn't one.
struct Written {
    std::string date, time;
};
Written written(int64_t at);
std::optional<int64_t> time_of(const std::string& date, const std::string& time);
// The clock starts somewhere in the past when nobody has set it.
constexpr int64_t clock_start = 1'767'225'600;  // 2026, when this was written
bool clock_is_set();
// When it was: `old`, with what is given as `at`, or as `qso_date` and `time_on`.
Written given_time(const json& given, Written old);
}  // namespace ox
