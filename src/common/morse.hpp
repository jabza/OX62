#pragma once
// The Morse code, and how long each press of the key is.
#include <chrono>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ox {
struct MorseSign {
    const char* code;  // like ".-"
    const char* text;  // in capitals; signs of more than one letter are in brackets, like "<AR>"
};
// Everything that can be sent or read. Where two have the same text, the first is the one to send.
std::span<const MorseSign> morse_signs();
// The sign a text begins with, whatever its case, or null when Morse has none for it.
const MorseSign* morse_at(std::string_view text);

// One press of the key and the rest after it.
struct MorseStep {
    std::chrono::microseconds down, up;
    size_t done;  // how much of the text is sent when this press ends
};
// Words a minute as "PARIS" counts them. dash is how many dots long a dash is, usually 3. What has no Morse
// is left out.
std::vector<MorseStep> morse_steps(const std::string& text, double wpm, double dash = 3);
}  // namespace ox
