#pragma once
// Reads the sites' answers. Nothing for an answer that isn't one; a report in it that makes no sense is left
// out.
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "report.hpp"

namespace ox::online::activity {
// Which frequencies the radio can tune to, and the band's name for them, "20m". Empty for the others.
using BandOf = std::function<std::string(int64_t hz)>;

struct Where {
    BandOf band;
    int region = 1;            // ITU, for the usual mode
    std::string by_continent;  // all of them are heard there, as that was asked for. Empty: anywhere
};

// www.hamqth.com/api/v2/spots
std::optional<std::vector<Report>> read_hamqth(std::string_view body, const Where& where);
// spothole.app/api/v3/spots
std::optional<std::vector<Report>> read_spothole(std::string_view body, const Where& where);

// Somebody heard by an automatic receiver.
struct Skimmed {
    std::string call, band;
    double when = 0;
};
// www.hamqth.com/api/v2/rbn: what the Reverse Beacon Network has heard
std::optional<std::vector<Skimmed>> read_rbn(std::string_view body, const BandOf& band, double now);
}  // namespace ox::online::activity
