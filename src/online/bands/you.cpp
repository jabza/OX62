#include "you.hpp"

#include <algorithm>

#include "../hostile.hpp"

namespace ox::online::bands {
void You::add(const nlohmann::json& rows, double since) {
    if (!rows.is_array()) return;
    for (const auto& row : rows) {
        const std::string call = text_of(row, "call", 16), band = text_of(row, "band", 8);
        const double last = number_of(row, "last").value_or(0);
        const bool by_a_person = text_of(row, "source", 8) == "you" || !text_of(row, "name", 1).empty() ||
                                 !text_of(row, "note", 1).empty();
        if (by_a_person || call.empty() || band.empty() || last < since) continue;
        HeardHere& h = bands_[band];
        h.last = std::max(h.last, last);
        if (!h.calls.insert(call).second) continue;  // in another mode as well
        if (const auto km = number_of(row, "km")) h.farthest_km = std::max(h.farthest_km.value_or(0), *km);
        const auto lat = number_of(row, "lat"), lon = number_of(row, "lon");
        if (!lat || !lon) continue;
        const bool known = std::any_of(h.places.begin(), h.places.end(),
                                       [&](const Position& p) { return p.lat == *lat && p.lon == *lon; });
        if (!known) h.places.push_back({*lat, *lon});
    }
}
}  // namespace ox::online::bands
