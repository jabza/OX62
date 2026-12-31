#include "stream.hpp"

#include "check.hpp"

using namespace ox::chip;
using Bytes = std::vector<uint8_t>;

static void put(Bytes& p, size_t at, uint32_t v) {
    for (size_t i = 0; i < 4; ++i) p[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

static Bytes sealed(Bytes p) {
    put(p, 548, checksum(p.data()));
    return p;
}

static Bytes packet(uint32_t key = 0) {
    Bytes p(packet_bytes);
    p[0] = p[3] = 0xaa;
    p[1] = p[2] = 0x55;
    // Every value there is, so also the two that have to be sent in another way.
    for (size_t i = 0; i < spectrum_points; ++i) p[4 + i] = static_cast<uint8_t>(i);
    put(p, 0x204, 1u << 1 | 1u << 3 | 1u << 11 | 1u << 12);
    p[0x208] = 77;
    p[0x209] = 50;
    p[0x20a] = 13;
    p[0x20c] = 138;
    p[0x20d] = 81;
    p[0x20e] = 64;
    put(p, 0x210, 0x10305);
    put(p, 0x220, key);
    return sealed(p);
}

static Bytes on_the_wire(const Bytes& packet) {
    Bytes w;
    for (const uint8_t b : packet) {
        if (b == 0xc0)
            w.insert(w.end(), {0xdb, 0xdc});
        else if (b == 0xdb)
            w.insert(w.end(), {0xdb, 0xdd});
        else
            w.push_back(b);
    }
    w.push_back(0xc0);
    return w;
}

struct Reader {
    Unpacker unpacker;
    std::vector<Packet> got;
    void feed(const Bytes& b) {
        unpacker.feed(b.data(), b.size(), [this](const Packet& p) { got.push_back(p); });
    }
    void packet(const Bytes& p) { feed(on_the_wire(p)); }
};

static void the_checksum() {
    Bytes p(packet_bytes);
    p[0] = p[3] = 0xaa;
    p[1] = p[2] = 0x55;
    for (size_t i = 4; i < 548; ++i) p[i] = static_cast<uint8_t>(i * 7 + 3);
    CHECK_EQ(checksum(p.data()), 0x2ef6b771u);  // worked out by other code
}

static void reads_all_of_it() {
    Reader r;
    r.feed({0xc0});
    r.packet(packet(0xe1));
    if (!CHECK_EQ(r.got.size(), 1u)) return;
    const Packet& p = r.got[0];
    for (size_t i = 0; i < spectrum_points; ++i) CHECK_EQ(int{p.spectrum[i]}, static_cast<int>(i & 0xff));
    CHECK(p.sending && p.external_power && p.power_button && p.squelched);
    CHECK(!p.atu_ready && !p.charging && !p.no_battery && !p.too_hot && !p.fm_squelched);
    CHECK_EQ(p.dbm, -73);
    CHECK_EQ(p.watts, 5.0);
    CHECK_EQ(p.swr, 1.3);
    CHECK_EQ(p.supply_volts, 13.8);
    CHECK_EQ(p.battery_volts, 8.1);
    CHECK_EQ(p.battery_percent, 64);
    CHECK_EQ(p.atu_network, 0x10305u);
    CHECK_EQ(p.mic_key, 0xe1u);
}

// A strong signal's number is below zero, and the battery's can be.
static void below_zero() {
    Reader r;
    Bytes p = packet();
    p[0x208] = static_cast<uint8_t>(-16);
    p[0x20e] = static_cast<uint8_t>(-1);
    r.feed({0xc0});
    r.packet(sealed(p));
    if (!CHECK_EQ(r.got.size(), 1u)) return;
    CHECK_EQ(r.got[0].dbm, 20);
    CHECK_EQ(r.got[0].battery_percent, -1);
}

// Serial ports hand over any number of bytes at a time, also half of the two that stand for one.
static void byte_by_byte() {
    Reader r;
    r.feed({0xc0});
    for (const uint8_t b : on_the_wire(packet())) r.feed({b});
    CHECK_EQ(r.got.size(), 1u);
}

static void starts_in_the_middle() {
    Reader r;
    Bytes w = on_the_wire(packet());
    r.feed(Bytes(w.begin() + 200, w.end()));  // no packet, and nothing to count as broken either
    CHECK_EQ(r.got.size(), 0u);
    CHECK_EQ(r.unpacker.bad(), 0u);
    r.feed(w);
    CHECK_EQ(r.got.size(), 1u);
}

static void broken_ones_are_refused() {
    const Bytes good = packet();
    // Any one bit wrong, anywhere but in the key, which has a test of its own.
    for (size_t at = 0; at < packet_bytes; at += 13) {
        Reader r;
        r.feed({0xc0});
        Bytes p = good;
        p[at] ^= 0x10;
        r.packet(p);
        if (at >= 0x220 && at < 0x224) continue;
        CHECK_EQ(r.got.size(), 0u);
        CHECK_EQ(r.unpacker.bad(), 1u);
        r.packet(good);  // and the next one is read again
        CHECK_EQ(r.got.size(), 1u);
    }
    for (const size_t length : {0u, 1u, 551u, 553u, 5000u}) {
        Reader r;
        r.feed({0xc0});
        Bytes p = good;
        p.resize(length, 0x42);
        r.packet(p);
        CHECK_EQ(r.got.size(), 0u);
        r.packet(good);
        CHECK_EQ(r.got.size(), 1u);
    }
}

static void another_start() {
    Reader r;
    r.feed({0xc0});
    Bytes p = packet();
    p[0] = 0xab;
    r.packet(sealed(p));
    CHECK_EQ(r.got.size(), 0u);
}

// Rubbish that never ends doesn't fill the memory, and what comes after it is read.
static void endless_rubbish() {
    Reader r;
    r.feed({0xc0});
    r.feed(Bytes(3'000'000, 0x55));
    r.feed({0xc0});
    r.packet(packet());
    CHECK_EQ(r.got.size(), 1u);
}

// The chip sometimes puts the new key in after it made the checksum. Without help, each press would cost a
// packet.
static void the_changed_key() {
    Reader r;
    r.feed({0xc0});
    r.packet(packet(0));
    Bytes pressed = packet(0);
    put(pressed, 0x220, 0x48);  // the checksum is that of the packet with no key
    r.packet(pressed);
    r.packet(packet(0x48));
    Bytes let_go = packet(0x48);
    put(let_go, 0x220, 0);
    r.packet(let_go);
    if (!CHECK_EQ(r.got.size(), 4u)) return;
    CHECK_EQ(r.got[1].mic_key, 0x48u);
    CHECK_EQ(r.got[3].mic_key, 0u);
    CHECK_EQ(r.unpacker.bad(), 0u);

    // It is for the key only. With anything else wrong as well, it's a broken packet.
    pressed[100] ^= 1;
    r.packet(pressed);
    CHECK_EQ(r.got.size(), 4u);
    // And a checksum that only fits a key from longer ago is wrong as well.
    Bytes old = packet(0x81);
    put(old, 0x220, 0x48);
    r.packet(old);
    CHECK_EQ(r.got.size(), 4u);
}

static void after_opening_again() {
    Reader r;
    r.feed({0xc0});
    const Bytes w = on_the_wire(packet());
    r.feed(Bytes(w.begin(), w.begin() + 300));
    r.unpacker.restart();
    r.feed(Bytes(w.begin() + 400, w.end()));
    r.feed(w);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.unpacker.bad(), 0u);
}

int main() {
    the_checksum();
    reads_all_of_it();
    below_zero();
    byte_by_byte();
    starts_in_the_middle();
    broken_ones_are_refused();
    another_start();
    endless_rubbish();
    the_changed_key();
    after_opening_again();
    return checks_failed();
}
