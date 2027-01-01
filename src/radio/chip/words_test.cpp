// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW
//   src/hw/x6200/hw_x6200.c, the flow and the start: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU
//   src/hw/x6200/hw_x6200.c: Copyright (c) 2026 RF.Guru

// The words as the library OpenX6X00 uses put them on the wire, read off a pretend I2C bus. And what must
// never be in them, whatever the settings are.
#include "words.hpp"

#include <cmath>
#include <functional>
#include <limits>

#include "check.hpp"

using namespace ox;
using chip::Settings;

struct Row {
    const char* what;
    int address;  // in bytes, as the chip counts
    uint32_t word;
    std::function<void(Settings&)> set;
};

// Each row builds on the ones before it.
static const std::vector<Row> rows{
    {"VFO A 14.074 MHz", 0x04, 0x00d6c090, [](Settings& s) { s.vfo[0].hz = 14'074'000; }},
    {"VFO B in use", 0x34, 0x00000001, [](Settings& s) { s.vfo_in_use = 1; }},
    {"filter 150 to 2850", 0x78, 0x00960b22,
     [](Settings& s) { s.filter_low_hz = 150, s.filter_high_hz = 2850; }},
    {"filter -4000 to 4000", 0x78, 0xf0600fa0,
     [](Settings& s) { s.filter_low_hz = -4000, s.filter_high_hz = 4000; }},
    {"RF gain 100, 5 W", 0x3c, 0x00003264, [](Settings& s) { s.rf_gain = 100, s.watts = 5; }},
    {"loudness of the lines and microphones", 0x50, 0x141e0a0a,
     [](Settings& s) { s.line_in = 10, s.line_out = 10, s.mic_gain = 30, s.hand_mic_gain = 20; }},
    {"microphone by itself, charging, squelch 20", 0x54, 0x01141412,
     [](Settings& s) { s.mic = 2, s.charging = true, s.squelch = 20, s.phones = false; }},
    {"VOX", 0x58, 0x047d0f32,
     [](Settings& s) {
         s.vox = true, s.vox_sensitivity = 50, s.vox_ignore_speaker = 30, s.vox_stop_ms = 500;
     }},
    {"NR 40, NB 10 wide and 10 strong", 0x5c, 0x030a0a28,
     [](Settings& s) { s.nr = s.nb = true, s.nr_strength = 40, s.nb_width = 10, s.nb_strength = 10; }},
    {"notch at 1000 Hz, 50 wide, by itself", 0x60, 0x020323e8,
     [](Settings& s) { s.notch = 2, s.notch_hz = 1000, s.notch_width_hz = 50; }},
    {"compression 4:1", 0x64, 0x00000012, [](Settings& s) { s.compression = 2; }},
    {"AGC", 0x6c, 0x000016c4,
     [](Settings& s) { s.agc_knee_db = -60, s.agc_slope_db = 6, s.agc_hang = true; }},
    {"monitor 30, 96 kHz wide", 0x74, 0x0000021e, [](Settings& s) { s.monitor = 30, s.span = 2; }},
    {"Morse", 0x84, 0x252bc50f,
     [](Settings& s) {
         s.wpm = 15, s.key = 1, s.iambic_b = true, s.tone_hz = 700, s.tone_volume = 10, s.trainer = true;
     }},
    {"break-in 100 ms, dash 3.0", 0x88, 0x001e0064, [](Settings& s) { s.break_in_ms = 100, s.dash = 3; }},
    {"microphone's tone", 0x94, 0x02a0001b, [](Settings& s) { s.mic_tone = {true, {-5, 0, 0, 0, 10}}; }},
    {"bias", 0xa4, 0x0eec0d20, [](Settings& s) { s.bias_driver = 3360, s.bias_final = 3820; }},
    {"RIT -120", 0xa8, 0xffffff88, [](Settings& s) { s.rit_hz = -120; }},
    {"tuner", 0x30, 0x00001000, [](Settings& s) { s.atu = true; }},
};

static void as_xiegu_has_them() {
    Settings s;
    for (const Row& row : rows) {
        row.set(s);
        const uint32_t got = chip::to_words(s)[static_cast<size_t>(row.address / 4)];
        if (!CHECK_EQ(got, row.word)) std::fprintf(stderr, "  that was: %s\n", row.what);
    }
}

// Each mode under the chip's own number.
static void modes() {
    const std::vector<std::pair<Mode, uint32_t>> all{
        {Mode::lsb, 0},  {Mode::lsb_d, 1}, {Mode::usb, 2}, {Mode::usb_d, 3}, {Mode::cw, 4},
        {Mode::cw_r, 5}, {Mode::am, 6},    {Mode::sam, 7}, {Mode::fm, 8},    {Mode::wfm, 9}};
    for (const auto& [mode, code] : all) {
        Settings s;
        s.vfo[0].mode = mode;
        s.vfo[1].mode = Mode::usb;
        CHECK_EQ(chip::to_words(s)[4], code);
        CHECK_EQ(chip::to_words(s)[10], 2u);
    }
}

// PRE, ATT and AGC are one setting for the radio, so they are the same on both VFOs.
static void both_vfos() {
    Settings s;
    s.pre = s.att = true;
    s.agc = 2;
    const auto w = chip::to_words(s);
    for (size_t at : {0u, 6u}) {
        CHECK_EQ(w[at + 2], 1u);
        CHECK_EQ(w[at + 3], 1u);
        CHECK_EQ(w[at + 5], 2u);
    }
}

// Every number as wrong as it can be.
static Settings all_at(double value) {
    const int n = value > 1e9         ? std::numeric_limits<int>::max()
                  : value < -1e9      ? std::numeric_limits<int>::min()
                  : std::isnan(value) ? 0
                                      : static_cast<int>(value);
    Settings s;
    s.vfo[0].hz = s.vfo[1].hz = n;
    s.vfo_in_use = s.agc = s.agc_ms = s.agc_knee_db = s.agc_slope_db = s.rf_gain = s.squelch = n;
    s.filter_low_hz = s.filter_high_hz = s.rit_hz = s.xit_hz = s.span = n;
    s.nr_strength = s.nb_strength = s.nb_width = s.notch = s.notch_hz = s.notch_width_hz = n;
    s.volume = s.monitor = s.line_in = s.line_out = s.mic = s.mic_gain = s.hand_mic_gain = s.compression = n;
    s.vox_sensitivity = s.vox_ignore_speaker = s.vox_stop_ms = s.wpm = s.key = s.tone_hz = s.tone_volume = n;
    s.break_in_ms = n;
    s.tone = s.fm_tone = s.mic_tone = {true, {n, n, n, n, n}};
    s.watts = s.dash = value;
    s.bias_driver = s.bias_final = static_cast<uint16_t>(n);
    s.atu_network = 0xffffffff;
    s.pre = s.att = s.agc_hang = s.nr = s.nb = s.phones = s.linux_on_speaker = s.vox = s.atu = s.iambic_b =
        true;
    s.trainer = s.charging = true;
    return s;
}

static void nonsense_never_gets_through() {
    const double inf = std::numeric_limits<double>::infinity();
    for (const double value : {-inf, -2e9, -1.0, 0.0, 1e4, 2e9, inf, std::nan("")}) {
        const auto w = chip::to_words(all_at(value));
        // Transmitting, writing the calibration or unknown bits can't come from here, whatever is asked.
        CHECK_EQ(w[12] & ~chip::quiet_switches, 0u);
        CHECK(w[1] >= 100'000 && w[1] <= 137'000'000);
        CHECK((w[15] >> 8 & 0xff) <= 80);
        CHECK((w[15] & 0xff) <= 100);
        CHECK_EQ(w[15] >> 16, 0u);
        CHECK((w[41] & 0xffff) >= 3024 && (w[41] & 0xffff) <= 3696);
        CHECK(w[41] >> 16 >= 3438 && w[41] >> 16 <= 4095);
        CHECK_EQ(w[17] & ~0x13f3fu, 0u);
        CHECK(w[14] <= 100);
        CHECK(w[13] <= 1);
        CHECK_EQ(w[chip::word_unknown], 0x0au);
    }
}

static void bias() {
    Settings s;
    s.bias_driver = 3500, s.bias_final = 3900;
    CHECK_EQ(chip::to_words(s)[41], 3500u | 3900u << 16);
    for (const auto& [driver, final] : std::vector<std::pair<uint16_t, uint16_t>>{
             {0, 0}, {3023, 3820}, {3697, 3820}, {3360, 3437}, {3360, 4096}, {0xffff, 0xffff}}) {
        s.bias_driver = driver, s.bias_final = final;
        CHECK_EQ(chip::to_words(s)[41], 3360u | 3820u << 16);
    }
}

// The WR12's way. The bit says nothing about sending.
static void back_to_front() {
    Settings s;
    CHECK_EQ(chip::to_words(s)[12], 0u);
    s.mirrored = true;
    CHECK_EQ(chip::to_words(s)[12], 0x800000u);
    CHECK_EQ(chip::bit_mirrored & (0x40000u | 0x4000u | 0x2000u | 0x8000u | 0x80000u), 0u);
}

int main() {
    as_xiegu_has_them();
    modes();
    both_vfos();
    nonsense_never_gets_through();
    bias();
    back_to_front();
    return checks_failed();
}
