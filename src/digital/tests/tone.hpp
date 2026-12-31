#pragma once
// A made-up mode that proves the whole way in and out: it reads a tone and sends a tone. It isn't on the
// radio: only a build with tests has it, and ox62-digital only with OX62_DIGITAL_TEST_MODE set.
//
// It is called "tone". Its kind "" has no turns, and "turns" has some of 3.75 s. It is in LSB-D below 10 MHz.
//
//   Look    tones  [{time (when it began), seconds, hz, late_s}, …]
//           told   what this part was told, in order: "opened", "began 2.0", "sent", "late", "stopped", …
//   Listen  tone_time {hz}: as System's time station does it: opened there, for listening only
//   Send    tone {seconds, parts, repeat, late}: in the next turn if it has turns; with repeat again in
//           every second one, until it's stopped; late: in the turn that has begun
#include "digital/part.hpp"

namespace ox::digital {
std::unique_ptr<Part> tone_part(Digital& digital);
}  // namespace ox::digital
