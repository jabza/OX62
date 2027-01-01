#pragma once
// The hand microphone's keys. The one that comes with the X6200 sends other codes for some than the older
// one, and has other bands printed on its numbers; no code means two things. Its talk button isn't here,
// because it goes to the chip directly.
#include <cstdint>
#include <string>

namespace ox::chip {
struct MicKey {
    std::string name;  // like "f1" or "volume_up"
    std::string band;  // "40m", when one is printed on it
};
// Empty for a code we don't know.
MicKey mic_key(uint32_t code);
}  // namespace ox::chip
