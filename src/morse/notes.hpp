#pragma once
// Morse as sound for the speaker, for the lessons. Nothing is keyed for it, so nothing can be sent.
#include <string>
#include <vector>

namespace ox::morse {
// tone_volume is that of KEY, 0 to 100, so that what is played and your own key sound alike. Silence comes
// first: the speaker's wire takes a moment to change from the receiver to us.
std::vector<float> notes(const std::string& text, double wpm, double tone_hz, int tone_volume, int rate);
constexpr double notes_begin_s = 0.3;
}  // namespace ox::morse
