#pragma once
// What PSK Reporter takes: one UDP packet with who we are and a list of who was heard. It's IPFIX (RFC 5101),
// as https://pskreporter.info/pskdev.html describes it.
#include <cstdint>
#include <string>
#include <vector>

namespace ox::online::psk {
struct Me {
    std::string call;  // with its ending
    std::string grid;  // only the first four characters are sent
    std::string program;
    bool operator==(const Me&) const = default;
};

struct Heard {
    std::string call, grid, band;
    int64_t hz = 0;
    int snr_db = 0;
    std::string mode;  // "FT8"
    double time = 0;   // UTC, when it began
};

// The numbers of one run of this program.
struct Sequence {
    uint32_t id = 0;       // by chance, always the same
    uint32_t reports = 0;  // so many were sent before this packet
};

// As many from the beginning of the list as fit; how many is in taken. With descriptors it also says how it
// is to be read, which the first few have to, and then one each hour.
std::string packet(const Me& me, const std::vector<Heard>& heard, double now, const Sequence& sequence,
                   bool descriptors, size_t& taken);
}  // namespace ox::online::psk
