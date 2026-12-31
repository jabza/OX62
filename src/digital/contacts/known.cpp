#include "known.hpp"

#include <algorithm>
#include <array>

namespace ox::digital::contacts {
namespace {
// Programmes for portable stations: everybody may answer.
constexpr std::array for_everybody{"POTA", "SOTA", "WWFF", "IOTA"};
constexpr std::array continents{"AF", "AN", "AS", "EU", "NA", "OC", "SA"};
}  // namespace

bool is_for_us(const std::string& only_to, const std::string& their_continent, const Home& home) {
    if (only_to.empty() || std::count(for_everybody.begin(), for_everybody.end(), only_to)) return true;
    if (only_to == "DX")
        return !home.continent.empty() && !their_continent.empty() && home.continent != their_continent;
    if (std::count(continents.begin(), continents.end(), only_to)) return only_to == home.continent;
    return only_to == home.prefix;
}
}  // namespace ox::digital::contacts
