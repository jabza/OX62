#pragma once
// Makes the sound of a JS8 message: one frame for each turn.
#include <memory>

#include "digital/modes.hpp"

namespace ox::digital {
std::unique_ptr<Sender> js8_sender(const Start& start);
}
