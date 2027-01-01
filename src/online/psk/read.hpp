#pragma once
// PSK Reporter's answer to who has heard a callsign, which is XML.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ox::online::psk {
struct HearsMe {
    std::string call, grid, mode;
    int64_t hz = 0;
    std::optional<int> snr_db;
    double time = 0;
};

// Newest first, each callsign once on each frequency's megahertz. Nothing when it isn't such an answer. of is
// the callsign that was asked for: about others nothing is taken.
std::optional<std::vector<HearsMe>> read_hears_me(std::string_view body, const std::string& of, double now);
}  // namespace ox::online::psk
