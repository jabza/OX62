#include "modes.hpp"

namespace ox::digital {
const Kind* Mode::kind(const std::string& wanted) const {
    if (wanted.empty()) return &kinds.front();
    for (const Kind& k : kinds)
        if (k.name == wanted) return &k;
    return nullptr;
}

size_t nearest_place(const std::vector<Place>& places, const std::string& band,
                     const std::string& else_band) {
    for (const std::string& wanted : {band, else_band, std::string("20m")})
        for (size_t i = 0; i < places.size(); ++i)
            if (places[i].band == wanted) return i;
    return 0;
}
}  // namespace ox::digital
