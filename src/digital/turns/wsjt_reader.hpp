#pragma once
// Reads FT8, FT4, FT2 and WSPR, with wsjt-codec doing the work.
#include <memory>
#include <string>
#include <vector>

#include "digital/modes.hpp"

namespace ox::digital {
// How one of these modes is read.
struct WsjtMode {
    std::string name;  // wsjt-codec's own for it
    double turn_s = 0;
    double wanted_s = 0;  // so much of the turn has a whole message in it, also a late one
    // How hard each look is, 1 to 3. With two, the first is there quickly and the other finds more. On the
    // first turn after it couldn't keep up only the lightest is used.
    std::vector<int> looks;
    int slower = 1;  // the sound is given to it stretched, so many times
    int cores = 1;
    int low_hz = 200, high_hz = 3000;
    double hangs_s = 60;  // silent for so long while there is work: it's started again
};

std::unique_ptr<Reader> wsjt_reader(const Start& start, const WsjtMode& mode);
}  // namespace ox::digital
