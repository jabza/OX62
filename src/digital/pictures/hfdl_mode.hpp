#pragma once
// The mode hfdl as the doors have it: the ground stations, the aircraft and their messages. Nothing can be
// sent.
#include <optional>
#include <vector>

#include "aircraft.hpp"
#include "digital/digital.hpp"
#include "ground_stations.hpp"

namespace ox::digital {
class HfdlMode {
public:
    explicit HfdlMode(Digital& digital);
    ~HfdlMode();
    HfdlMode(const HfdlMode&) = delete;
    HfdlMode& operator=(const HfdlMode&) = delete;

    Mode mode();
    void begins();  // it was opened, or is on another frequency

private:
    std::optional<Position> here() const;
    const GroundStation& station() const;  // the one the person chose, or the nearest
    std::vector<int> khz() const;          // its frequencies, from the best one now
    json stations() const;
    json signals() const;
    void choose(int id);
    void heard(const std::string& line);

    Digital& digital_;
    AircraftHeard heard_;
    int signals_ = 0;
    double since_ = 0;
    size_t shown_ = 0;
    Loop::Id leaving_;
};
}  // namespace ox::digital
