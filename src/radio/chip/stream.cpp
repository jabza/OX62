// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW
//   src/hw/x6200/hw_x6200.c, the flow and the start: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
//   src/hw/x6200/hw_x6200.c: Copyright (c) 2026 RF.Guru

#include "stream.hpp"

#include <algorithm>
#include <cstring>

namespace ox::chip {
namespace {
constexpr uint8_t end_mark = 0xc0, escape = 0xdb, escaped_end = 0xdc, escaped_escape = 0xdd;
constexpr size_t key_at = 0x220, checksum_at = 0x224;

uint32_t word_at(const uint8_t* p) {
    return p[0] | uint32_t{p[1]} << 8 | uint32_t{p[2]} << 16 | uint32_t{p[3]} << 24;
}

Packet read_packet(const uint8_t* p) {
    Packet r;
    std::copy_n(p + 4, spectrum_points, r.spectrum.begin());
    const uint32_t flags = word_at(p + 0x204);
    const auto flag = [&](int bit) { return (flags >> bit & 1) != 0; };
    r.sending = flag(1);
    r.atu_ready = flag(2);
    r.external_power = flag(3);
    r.charging = flag(4);
    r.no_battery = flag(5);
    r.battery_too_hot = flag(6);
    r.battery_too_cold = flag(16);
    r.supply_too_low = flag(14);
    r.too_hot = flag(7);
    r.power_button = flag(11);
    r.squelched = flag(12);
    r.fm_squelched = flag(13);
    r.dbm = 4 - static_cast<int8_t>(p[0x208]);
    r.watts = p[0x209] / 10.0;
    r.swr = p[0x20a] / 10.0;
    r.supply_volts = p[0x20c] / 10.0;
    r.battery_volts = p[0x20d] / 10.0;
    r.battery_percent = static_cast<int8_t>(p[0x20e]);
    r.battery_celsius = static_cast<int8_t>(p[0x20f]);
    r.atu_network = word_at(p + 0x210);
    r.mic_key = word_at(p + key_at);
    return r;
}
}  // namespace

uint32_t checksum(const uint8_t* packet) {
    uint32_t c = 0xffffffff;
    for (size_t word = 0; word < checksum_at / 4; ++word)
        for (size_t byte = 4; byte-- > 0;) {
            c ^= uint32_t{packet[word * 4 + byte]} << 24;
            for (int bit = 0; bit < 8; ++bit) c = c & 0x80000000 ? c << 1 ^ 0x04c11db7 : c << 1;
        }
    return c;
}

void Unpacker::restart() {
    packet_.clear();
    escaped_ = in_step_ = false;
}

void Unpacker::feed(const uint8_t* bytes, size_t count, const std::function<void(const Packet&)>& fn) {
    for (size_t i = 0; i < count; ++i) {
        uint8_t b = bytes[i];
        if (b == end_mark) {
            if (in_step_) finish(fn);
            packet_.clear();
            escaped_ = false;
            in_step_ = true;
            continue;
        }
        if (!in_step_) continue;
        if (b == escape && !escaped_) {
            escaped_ = true;
            continue;
        }
        if (escaped_) {
            escaped_ = false;
            b = b == escaped_end ? end_mark : b == escaped_escape ? escape : b;
        }
        // One more than fits is enough to know that it is no packet, however long the rubbish goes on.
        if (packet_.size() <= packet_bytes) packet_.push_back(b);
    }
}

void Unpacker::finish(const std::function<void(const Packet&)>& fn) {
    if (packet_.empty()) return;
    static constexpr uint8_t start[] = {0xaa, 0x55, 0x55, 0xaa};
    if (packet_.size() != packet_bytes || std::memcmp(packet_.data(), start, sizeof start) != 0) {
        ++bad_;
        return;
    }
    uint8_t* p = packet_.data();
    const uint32_t sent = word_at(p + checksum_at);
    std::array<uint8_t, 4> key;
    std::copy_n(p + key_at, 4, key.begin());
    if (checksum(p) != sent) {
        // The chip sometimes changes the key after it made the checksum. With the key from before, it is
        // right.
        std::copy_n(last_key_.begin(), 4, p + key_at);
        if (checksum(p) != sent) {
            ++bad_;
            return;
        }
        std::copy_n(key.begin(), 4, p + key_at);
    }
    last_key_ = key;
    fn(read_packet(p));
}
}  // namespace ox::chip
