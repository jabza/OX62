#pragma once
// Makes a recording of a voice ready to send.
#include <span>
#include <vector>

namespace ox {
// The loudest the radio chip gets. Above it the voice would be squashed, and splatter over the band.
constexpr float loudest = 0.8f;

// Takes out the hand microphone's hum and whistles, cuts the quiet from both ends, and makes it as loud as
// `loudest`. Empty when nobody said anything.
std::vector<float> clean_speech(std::vector<float> samples, int rate);

// Louder or quieter by this many dB, and never above `loudest`.
void change_level(std::span<float> samples, double db);

// The loudest sample, in dB below the most there can be. -100 for silence.
double level_db(std::span<const float> samples);

constexpr double heard_nothing_db = -40;
}  // namespace ox
