#pragma once
// The code of PSK31 and PSK63: usual letters are short, every one begins and ends with 1 and has no two 0s in
// it. Two 0s stand between the letters.
#include <array>
#include <string_view>

namespace ox::digital::text {
extern const std::array<std::string_view, 128> varicode;
}  // namespace ox::digital::text
