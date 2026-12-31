#pragma once
// Where the person left the radio: what Settings keeps for us between starts.
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include "chip/calibration.hpp"
#include "filter.hpp"

namespace ox::radio {
struct Spot {
    int64_t hz = 14'200'000;  // as shown: with a transverter that is the real frequency
    Mode mode = Mode::usb;
    bool operator==(const Spot&) const = default;
};

struct Place {
    int vfo = 0;  // 0 is A
    std::array<Spot, 2> vfos;
    std::map<std::string, Spot> bands;  // where the person last was on each, by Band::key()
    std::map<Group, Filter> filters;
    std::map<int64_t, uint32_t> atu;  // what the tuner found, by frequency in steps of 25 kHz
    // The factory's own bands where the chip may transmit. Only the chip knows them, and RX only shuts them.
    std::optional<chip::BandSwitches> chip_bands;
    bool operator==(const Place&) const = default;
};

json to_json(const Place& p);
// Whatever is missing or makes no sense is as on a new radio.
Place place_from(const json& j);

bool can_receive(int64_t chip_hz);
}  // namespace ox::radio
