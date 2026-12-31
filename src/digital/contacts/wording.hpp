#pragma once
// The messages that are ready to send in RTTY, PSK31, PSK63, Olivia and JS8. In the first four a person can
// change their wording; JS8's are read by other people's programs.
#include <map>
#include <string>
#include <vector>

namespace ox::digital::contacts {
// What goes in the place of {MY}, {TO}, {RST}, {GRID} and {NAME}.
struct Fill {
    std::string my, to, rst, grid, name;
};

const std::vector<std::string>& typed_messages();  // "cq", "answer", "report", "goodbye"
std::string usual_wording(const std::string& name);
// What goes out. A part between commas or hyphens with your grid square or name in it is left out when it
// isn't known. capitals is for RTTY, which has no small letters and no hyphens.
std::string filled(const std::string& wording, const Fill& fill, bool capitals);
bool needs_their_call(const std::string& wording);
// One line of ordinary letters, as a person typed it. Refused when it's too long.
std::string one_line(const std::string& typed);

const std::vector<std::string>& js8_messages();  // "snr", "snr?", "grid?", "hearing?", "agn?", "rr", "73"
std::string js8_text(const std::string& name, const std::string& to, const std::string& report);

// The one that comes next, after this one.
std::string likely_after(const std::string& name);
}  // namespace ox::digital::contacts
