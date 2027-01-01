#pragma once
// Where the radio is, and the false signals it makes itself. Both come from Stations.
#include <functional>
#include <optional>
#include <vector>

#include "common/bus.hpp"
#include "common/geo.hpp"

namespace ox::scanner {
class Around {
public:
    Around(Bus& bus, std::function<void()> changed);

    int region() const { return region_; }  // of the world's band plans, 1 to 3
    const std::optional<Position>& at() const { return at_; }
    const std::vector<int64_t>& birdies() const { return birdies_; }  // lowest first

private:
    Client stations_;
    int region_ = 1;
    std::optional<Position> at_;
    std::vector<int64_t> birdies_;
};
}  // namespace ox::scanner
