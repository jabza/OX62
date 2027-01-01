// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW
//   src/hw/x6200/hw_x6200.c: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU (the flow decoding, the init
//   sequence) src/hw/x6200/hw_x6200.c: Copyright (c) 2026 RF.Guru src/pa_bias.h, src/pa_bias.c: Copyright (c)
//   2026 RF.Guru

#include "words.hpp"

#include <algorithm>
#include <cmath>

namespace ox::chip {
namespace {
// value brought between low and high, as `bits` bits starting at `at`. Negative numbers are two's complement.
uint32_t field(double value, double low, double high, int at, int bits) {
    const double v = std::isfinite(value) ? std::clamp(value, low, high) : low;
    const auto whole = static_cast<uint32_t>(static_cast<int32_t>(std::lround(v)));
    return bits == 32 ? whole : (whole & ((1u << bits) - 1)) << at;
}

uint32_t tone_word(const Tone& t) {
    if (!t.on) return 0;
    uint32_t w = 1u << 25;
    for (int i = 0; i < 5; ++i) w |= field(t.db[static_cast<size_t>(i)], -10, 10, i * 5, 5);
    return w;
}

uint32_t mode_code(Mode m) {
    constexpr std::array<uint32_t, 10> codes{0, 2, 1, 3, 4, 5, 6, 7, 8, 9};  // in the order of Mode
    return codes[static_cast<size_t>(m)];
}

// Without bias, or with too much, the transmitter's transistors are at risk. A value outside 10 % of what
// Xiegu uses means it was read wrongly.
bool good_bias(uint16_t driver, uint16_t final) {
    return driver >= 3024 && driver <= 3696 && final >= 3438 && final <= 4095;
}
}  // namespace

Words to_words(const Settings& s) {
    Words w{};
    for (size_t i = 0; i < 2; ++i) {
        const size_t at = i * 6;
        w[at + 1] = static_cast<uint32_t>(std::clamp<int64_t>(s.vfo[i].hz, 100'000, 137'000'000));
        w[at + 2] = s.att;
        w[at + 3] = s.pre;
        w[at + 4] = mode_code(s.vfo[i].mode);
        w[at + 5] = field(s.agc, 0, 2, 0, 8);
    }
    w[12] = (s.atu ? bit_atu : 0) | (s.linux_on_speaker ? bit_linux_on_speaker : 0) |
            (s.mirrored ? bit_mirrored : 0);
    w[13] = s.vfo_in_use == 1;
    w[14] = field(s.volume, 0, 100, 0, 8);
    w[15] = field(s.rf_gain, 0, 100, 0, 8) | field(s.watts * 10, 0, 80, 8, 8);
    w[17] = s.atu_network & 0x13f3f;
    w[20] = field(s.line_in, 0, 36, 0, 8) | field(s.line_out, 0, 36, 8, 8) | field(s.mic_gain, 0, 50, 16, 8) |
            field(s.hand_mic_gain, 0, 50, 24, 8);
    w[21] = field(s.mic, 0, 2, 0, 2) | uint32_t{s.charging} << 4 | uint32_t{s.phones} << 5 |
            field(s.squelch, 0, 100, 8, 8) | field(s.squelch, 0, 100, 16, 8) | uint32_t{s.squelch > 0} << 24;
    w[22] = field(s.vox_sensitivity, 0, 100, 0, 7) | field(s.vox_ignore_speaker, 0, 100, 7, 7) |
            field(s.vox_stop_ms, 100, 2000, 14, 12) | uint32_t{s.vox} << 26;
    w[23] = field(s.nr_strength, 0, 60, 0, 8) | field(s.nb_width, 0, 100, 8, 8) |
            field(s.nb_strength, 0, 100, 16, 8) | uint32_t{s.nr} << 24 | uint32_t{s.nb} << 25;
    w[24] = field(s.notch_hz, 100, 3000, 0, 12) | field(s.notch_width_hz, 10, 100, 12, 12) |
            field(s.notch, 0, 2, 24, 2);
    w[25] = s.compression > 0 ? field(s.compression, 1, 3, 0, 4) | 0x10 : 0;
    w[27] =
        field(s.agc_knee_db, -100, 0, 0, 8) | field(s.agc_slope_db, 0, 10, 8, 4) | uint32_t{s.agc_hang} << 12;
    w[28] = field(s.agc_ms, 10, 10'000, 0, 32);
    w[29] = field(s.monitor, 0, 100, 0, 8) | field(s.span, 0, 3, 8, 4);
    w[30] = field(s.filter_high_hz, -8000, 8000, 0, 16) | field(s.filter_low_hz, -8000, 8000, 16, 16);
    // What it does isn't known. Xiegu's own app writes this at every start.
    w[word_unknown] = 0x0a;
    w[33] = field(s.wpm, 5, 50, 0, 8) | field(s.key, 0, 2, 8, 2) | uint32_t{s.iambic_b} << 10 |
            field(s.tone_hz, 400, 1200, 12, 11) | field(s.tone_volume, 0, 63, 23, 6) |
            uint32_t{s.trainer} << 29;
    w[34] = field(s.break_in_ms, 0, 1000, 0, 16) | field(s.dash * 10, 25, 45, 16, 16);
    w[35] = tone_word(s.tone);
    w[36] = tone_word(s.fm_tone);
    w[37] = tone_word(s.mic_tone);
    const bool bias = good_bias(s.bias_driver, s.bias_final);
    w[41] = bias ? s.bias_driver | uint32_t{s.bias_final} << 16 : 3360u | 3820u << 16;
    w[42] = field(s.rit_hz, -1500, 1500, 0, 32);
    w[word_xit] = field(s.xit_hz, -1500, 1500, 0, 32);
    return w;
}
}  // namespace ox::chip
