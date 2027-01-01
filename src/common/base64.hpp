#pragma once
// Bytes as plain letters: for files that go over D-Bus or to a site, where only text may be.
#include <optional>
#include <string>
#include <string_view>

namespace ox {
std::string base64(std::string_view bytes);
// Spaces and line ends in it don't matter. Nothing when it's anything else.
std::optional<std::string> from_base64(std::string_view text);
}  // namespace ox
