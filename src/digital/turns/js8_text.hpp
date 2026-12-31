#pragma once
// What a JS8 frame says.
#include <string>

namespace ox::digital {
// The bits that come with each frame.
constexpr int js8_first = 1, js8_last = 2, js8_typed = 4;

// frame: its 12 letters, as JS8Core gives them. Empty when it says nothing. The frames of a message fit
// together as they are, so one that isn't the last ends with a space where one belongs.
std::string js8_text(const std::string& frame, int bits);
}  // namespace ox::digital
