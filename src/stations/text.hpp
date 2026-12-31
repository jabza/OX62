#pragma once
// Comparing names the way people type them.
#include <string>

namespace ox::stations {
// Small letters without accents: "Córdoba Volmet" is "cordoba volmet".
std::string plain(const std::string& text);
// And without blanks, dashes and the like, as the towns are stored: "Saint-Denis" is "saintdenis".
std::string letters_only(const std::string& text);
}  // namespace ox::stations
