// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/radio_types.h: Copyright (c) 2026 RF.Guru

#include "mic_keys.hpp"

#include <map>

namespace ox::chip {
MicKey mic_key(uint32_t code) {
    // From OpenX6X00's src/radio_types.h, and the bands from the table in its manual.
    static const std::map<uint32_t, MicKey> keys{
        // both microphones
        {0xe1, {"1", "160m"}},
        {0xe2, {"2", "80m"}},
        {0x24, {"ce", ""}},
        {0x28, {"f_inp", ""}},
        {0x48, {"f1", ""}},
        {0x44, {"f2", ""}},
        {0x84, {"up", ""}},
        {0x04, {"down", ""}},
        {0x81, {"vm", ""}},
        {0xe8, {"mode", ""}},
        // the X6200's; its point is the * key
        {0x18, {"3", "60m"}},
        {0x19, {"4", "40m"}},
        {0x1a, {"5", "30m"}},
        {0x1b, {"6", "20m"}},
        {0x1c, {"7", "17m"}},
        {0x1d, {"8", "15m"}},
        {0x1e, {"9", "12m"}},
        {0x1f, {"dot", "10m"}},
        {0x17, {"0", "6m"}},
        {0x13, {"f3", ""}},
        {0x14, {"volume_up", ""}},
        {0x15, {"volume_down", ""}},
        {0x16, {"a_b", ""}},
        {0x12, {"band_up", ""}},
        {0x11, {"band_down", ""}},
        // the older one's; its 0 is for 2 m, which this radio doesn't have
        {0xe4, {"3", "40m"}},
        {0x61, {"4", "30m"}},
        {0x62, {"5", "20m"}},
        {0x64, {"6", "17m"}},
        {0xa1, {"7", "15m"}},
        {0xa2, {"8", "12m"}},
        {0xa4, {"9", "10m"}},
        {0x21, {"dot", "6m"}},
        {0x22, {"0", ""}},
        {0xc1, {"spch", ""}},
        {0xc2, {"tuner", ""}},
        {0xc4, {"xfc", ""}},
        {0x82, {"nw", ""}},
        {0x68, {"fil", ""}},
        {0xa8, {"gene", ""}},
    };
    const auto it = keys.find(code);
    return it == keys.end() ? MicKey{} : it->second;
}
}  // namespace ox::chip
