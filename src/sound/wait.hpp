#pragma once
// For the tests: running the loop until something is true, and taking PipeWire away.
#include <cstdlib>
#include <string>

#include "until.hpp"

namespace ox {
inline void private_pipewire(const std::string& what) {
    [[maybe_unused]] int r = std::system((OX62_PRIVATE_PIPEWIRE " " + what).c_str());
}
}  // namespace ox
