#pragma once
// The hand microphone's keys. The one that comes with the X6200 sends other codes for some than the older
// one; no code means two things. Its talk button isn't here, because it goes to the chip directly.
#include <cstdint>
#include <string>

namespace ox::chip {
// A name like "f1" or "volume_up", or nothing for a code we don't know.
std::string mic_key_name(uint32_t code);
}  // namespace ox::chip
