#pragma once
// Reads JS8 at all four speeds at the same time, with JS8Core.
#include <memory>

#include "digital/modes.hpp"

namespace ox::digital {
std::unique_ptr<Reader> js8_reader(const Start& start);
}
