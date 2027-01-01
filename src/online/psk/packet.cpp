#include "packet.hpp"

#include <algorithm>
#include <cmath>

namespace ox::online::psk {
namespace {
constexpr size_t most = 1200;  // bytes: one packet on every network, without being cut into pieces
constexpr size_t longest_text = 254;
constexpr uint16_t receiver = 0x9992, sender = 0x9993;
constexpr uint32_t of_psk_reporter = 30351;  // its own fields, by its number at IANA
constexpr uint16_t any_length = 0xFFFF;

class Bytes {
public:
    void number(uint64_t n, int bytes) {
        for (int i = bytes - 1; i >= 0; --i) all += static_cast<char>(n >> (8 * i));
    }
    void text(const std::string& s) {
        const size_t size = std::min(s.size(), longest_text);
        number(size, 1);
        all.append(s, 0, size);
    }
    // A set begins with what it is and its length, and ends on a whole four bytes.
    void set(uint16_t what, std::string content) {
        content.append((4 - content.size() % 4) % 4, '\0');
        number(what, 2);
        number(content.size() + 4, 2);
        all += content;
    }
    std::string all;
};

void own_field(Bytes& b, uint16_t field, uint16_t length) {
    b.number(0x8000 | field, 2);
    b.number(length, 2);
    b.number(of_psk_reporter, 4);
}

// Who hears: callsign, grid square and program.
std::string receiver_descriptor() {
    Bytes b;
    b.number(receiver, 2);
    b.number(3, 2);  // fields
    b.number(1, 2);  // of which are the same for a whole packet
    for (const uint16_t field : {2, 4, 8}) own_field(b, field, any_length);
    return b.all;
}

// Who was heard: callsign, frequency, strength, mode, where that comes from, grid square and time.
std::string sender_descriptor() {
    Bytes b;
    b.number(sender, 2);
    b.number(7, 2);
    own_field(b, 1, any_length);
    own_field(b, 5, 4);
    own_field(b, 6, 1);
    own_field(b, 10, any_length);
    own_field(b, 11, 1);
    own_field(b, 3, any_length);
    b.number(150, 2);  // IANA's own: seconds since 1970
    b.number(4, 2);
    return b.all;
}

std::string record(const Heard& h) {
    Bytes b;
    b.text(h.call);
    b.number(static_cast<uint64_t>(h.hz), 4);
    b.number(static_cast<uint8_t>(static_cast<int8_t>(std::clamp(h.snr_db, -128, 127))), 1);
    b.text(h.mode);
    b.number(1, 1);  // read by a program, not typed
    b.text(h.grid);
    b.number(static_cast<uint64_t>(h.time), 4);
    return b.all;
}
}  // namespace

std::string packet(const Me& me, const std::vector<Heard>& heard, double now, const Sequence& sequence,
                   bool descriptors, size_t& taken) {
    Bytes b;
    if (descriptors) {
        b.set(3, receiver_descriptor());
        b.set(2, sender_descriptor());
    }
    Bytes who;
    who.text(me.call);
    who.text(me.grid.substr(0, 4));
    who.text(me.program);
    b.set(receiver, who.all);

    constexpr size_t header = 16, set_header = 4, padding = 3;
    const size_t room = most - header - b.all.size() - set_header - padding;
    std::string records;
    taken = 0;
    for (const Heard& h : heard) {
        const std::string r = record(h);
        if (records.size() + r.size() > room) break;
        records += r;
        ++taken;
    }
    b.set(sender, records);

    Bytes all;
    all.number(10, 2);  // IPFIX
    all.number(header + b.all.size(), 2);
    all.number(static_cast<uint64_t>(now), 4);
    all.number(sequence.reports, 4);
    all.number(sequence.id, 4);
    return all.all + b.all;
}
}  // namespace ox::online::psk
