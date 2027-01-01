#pragma once
// Every site OX62 asks or sends to, and what it allows. The rules were read on the sites' own pages on
// 31 December 2026 and 1 January 2027. A new one gets its row here and its credit in licences/list.txt, and
// is asked by this name only.
#include <cstdint>
#include <map>
#include <string>

namespace ox::online {
struct Site {
    std::string address;  // "https://www.hamqth.com", what comes before every path
    int apart_s;          // at least so long between two questions, whoever asks
    size_t most;          // bytes, unpacked. An answer that is longer is thrown away
};
using Sites = std::map<std::string, Site>;

const Sites& the_sites();

// The same sites, all played by one program on this computer: http://127.0.0.1:PORT/NAME for each. Only
// for tests, and the only way to anything that isn't https.
struct Pretend {
    uint16_t port = 0;
    Sites sites() const;
};
}  // namespace ox::online
