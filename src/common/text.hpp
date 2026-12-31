#pragma once
// Text that a person typed, or that came from another program.
#include <string>

#include "bus.hpp"

namespace ox {
// How many characters a text has, which isn't how many bytes.
size_t letters(const std::string& text);
// The text without spaces at both ends. Refused when it's too long, or has anything but text in it.
std::string plain_text(const json& value, const std::string& label, size_t longest);
}  // namespace ox
