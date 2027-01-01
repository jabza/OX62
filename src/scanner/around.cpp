#include "around.hpp"

#include <algorithm>

namespace ox::scanner {
Around::Around(Bus& bus, std::function<void()> changed) : stations_(bus, "Stations") {
    stations_.follow("place", [this, changed](const json& place) {
        if (!place.is_object()) return;
        region_ = place.value("region", 1);
        at_.reset();
        if (place.value("lat", json()).is_number() && place.value("lon", json()).is_number())
            at_ = Position{place["lat"], place["lon"]};
        changed();
    });
    stations_.follow("birdies", [this, changed](const json& all) {
        birdies_.clear();
        if (all.is_object())
            for (const json& b : all.value("list", json::array()))
                birdies_.push_back(b.value("hz", int64_t{0}));
        std::sort(birdies_.begin(), birdies_.end());
        changed();
    });
}
}  // namespace ox::scanner
