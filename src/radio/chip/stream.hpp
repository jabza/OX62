#pragma once
// The radio chip's stream of packets: bytes in, packets out. About 28 a second, each with the spectrum, the
// meters, the battery and what the hand microphone's keys are doing.
//
// The layout is from gdyuldin's x6200control and OpenX6X00's hw_x6200.c (both LGPL 2.1 or later).
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace ox::chip {
constexpr size_t packet_bytes = 552;
constexpr size_t spectrum_points = 512;

struct Packet {
    std::array<uint8_t, spectrum_points> spectrum{};  // dBm + 126, the lowest frequency first
    // The only truth about transmitting, whoever keyed it.
    bool sending = false;
    bool atu_ready = false;  // false while it tunes
    bool external_power = false, charging = false, no_battery = false;
    bool too_hot = false;
    bool power_button = false;  // held down
    bool squelched = false, fm_squelched = false;
    int dbm = 0;                // before the corrections for PRE, ATT and RF gain
    double watts = 0, swr = 0;  // only while sending
    double supply_volts = 0, battery_volts = 0;
    int battery_percent = 0;
    uint32_t atu_network = 0;
    uint32_t mic_key = 0;  // 0 is none
};

// CRC-32/MPEG-2 over the first 548 bytes, each word's highest byte first.
uint32_t checksum(const uint8_t* packet);

class Unpacker {
public:
    // Calls fn for each good packet the bytes complete.
    void feed(const uint8_t* bytes, size_t count, const std::function<void(const Packet&)>& fn);
    // Forgets a half packet. For after the port was opened again.
    void restart();
    uint64_t bad() const { return bad_; }  // whole packets that had to be thrown away

private:
    void finish(const std::function<void(const Packet&)>& fn);

    std::vector<uint8_t> packet_;
    bool escaped_ = false;
    bool in_step_ = false;  // false until the first end mark: what comes before it is the tail of a packet
    std::array<uint8_t, 4> last_key_{};
    uint64_t bad_ = 0;
};
}  // namespace ox::chip
