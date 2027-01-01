// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW
//   src/hw/x6200/hw_x6200.c, the flow and the start: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
//   src/hw/x6200/hw_x6200.c: Copyright (c) 2026 RF.Guru

#pragma once
// The radio chip's settings, and the 54 words it wants them in. A plain function: the same settings always
// give the same words, so nothing ever has to read a word back, change it and write it.
//
// There is no field here for anything that transmits. Those bits come from the keyer alone (keyer.hpp).
//
// The table of words is from gdyuldin's x6200control and OpenX6X00's hw_x6200.c (both LGPL 2.1 or later).
#include <array>
#include <cstdint>

#include "common/bands.hpp"

namespace ox::chip {
using Words = std::array<uint32_t, 54>;

// Words other parts of the link need to know by name.
constexpr size_t word_hz_a = 1, word_hz_b = 7, word_switches = 12, word_vfo = 13, word_power = 15,
                 word_unknown = 32, word_xit = 43;
constexpr uint32_t bit_linux_on_speaker = 0x8, bit_atu = 0x1000, bit_mirrored = 0x800000;
// All that may be on without the keyer.
constexpr uint32_t quiet_switches = bit_linux_on_speaker | bit_atu | bit_mirrored;

struct Vfo {
    int64_t hz = 14'285'000;
    Mode mode = Mode::usb;
};

struct Tone {
    bool on = false;
    std::array<int, 5> db{};  // -10 to 10, lowest tone first
};

// Everything out of range is brought into range, so no mistake elsewhere reaches the chip.
struct Settings {
    std::array<Vfo, 2> vfo;
    int vfo_in_use = 0;
    bool mirrored = false;  // a WR12 hands over what it hears back to front, and this turns it round

    bool pre = false, att = false;
    int agc = 1;  // 0 off, 1 slow, 2 fast
    int agc_ms = 1000, agc_knee_db = -60, agc_slope_db = 6;
    bool agc_hang = false;
    int rf_gain = 100, squelch = 0;  // 0-100
    int filter_low_hz = 100, filter_high_hz = 2600;
    int rit_hz = 0, xit_hz = 0;
    int span = 0;  // the picture is 384 kHz halved this many times, 0-3

    bool nr = false, nb = false;
    int nr_strength = 0;                  // 0-60
    int nb_strength = 10, nb_width = 10;  // 0-100
    int notch = 0;                        // 0 off, 1 by hand, 2 finds the whistle by itself
    int notch_hz = 1000, notch_width_hz = 50;

    int volume = 0, monitor = 0;  // 0-100
    bool phones = true;
    bool linux_on_speaker = false;    // the speaker plays Linux's sound in place of the receiver
    int line_in = 10, line_out = 10;  // 0-36
    Tone tone, fm_tone, mic_tone;

    double watts = 0;
    int mic = 2;                            // 0 built in, 1 hand, 2 whichever is plugged in
    int mic_gain = 30, hand_mic_gain = 20;  // 0-50
    int compression = 0;                    // 0 off, 1-3
    bool vox = false;
    int vox_sensitivity = 0, vox_ignore_speaker = 0, vox_stop_ms = 500;
    uint16_t bias_driver = 3360, bias_final = 3820;

    bool atu = false;
    uint32_t atu_network = 0;  // as the chip reported it after tuning

    int wpm = 15;
    int key = 0;  // 0 straight, 1 paddle, 2 paddle with dot and dash swapped
    bool iambic_b = false, trainer = false;
    int tone_hz = 700, tone_volume = 10;  // volume 0-63
    int break_in_ms = 100;
    double dash = 3.0;  // how many dots long

    bool charging = true;
};

Words to_words(const Settings& s);
}  // namespace ox::chip
