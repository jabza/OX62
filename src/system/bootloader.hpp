// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   tools/base_update/base_flash.c: names no author. MAVProxyUser wrote it, says OpenX6X00's CREDITS.md

#pragma once
// Writes the radio chip's firmware, the way Xiegu's own app does it. Taken over from OpenX6X00's updater,
// tools/base_update/base_flash.c, which has done this on a real radio.
//
// Nothing else may use the chip or its serial line meanwhile. This doesn't check the file: see firmware.hpp.
#include <chrono>
#include <functional>
#include <string>

namespace ox::system {
struct ChipDevices {
    std::string chip;    // /dev/i2c-0, or unix:PATH for the pretend chip
    std::string stream;  // /dev/ttyS1, or the pretend chip's
};

enum class Written {
    yes,
    not_begun,  // nothing on the chip has changed
    halfway,    // the chip has no firmware now, but still takes one
};

// Takes about half a minute. `percent` is called along the way, from this thread. `patience` is how long one
// answer may take.
Written write_firmware(const ChipDevices& devices, const std::string& firmware,
                       const std::function<void(int)>& percent,
                       std::chrono::milliseconds patience = std::chrono::seconds(5));
}  // namespace ox::system
