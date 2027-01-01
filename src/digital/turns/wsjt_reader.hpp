#pragma once
// Reads FT8, FT4, FT2 and WSPR, with wsjt-codec doing the work.
#include <algorithm>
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
    double later_s = 0;     // the second look has the sound from here on, and so finds who sends late
    double step_s = 0.288;  // wsjt-codec says in steps of this how much sound a look has
    int slower = 1;         // the sound is given to it stretched, so many times
    int cores = 1;
    int low_hz = 200, high_hz = 3000;
    // Silent for so long while there is work: it's started again. WSPR says nothing until it has looked at
    // everything, and that takes more than a minute when the radio is busy.
    double hangs_s = std::max(60.0, 1.5 * turn_s);
};

std::unique_ptr<Reader> wsjt_reader(const Start& start, const WsjtMode& mode);
}  // namespace ox::digital
