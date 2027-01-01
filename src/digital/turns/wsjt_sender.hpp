#pragma once
// Makes the sound of an FT8, FT4, FT2 or WSPR message, with a wsjt-codec of its own: none that reads can be
// asked for a sound.
#include <memory>
#include <string>

#include "digital/modes.hpp"

namespace ox::digital {
// name: wsjt-codec's own for the mode. faster: its sound is played so many times faster, for FT2.
std::unique_ptr<Sender> wsjt_sender(const Start& start, const std::string& name, int faster = 1);
}  // namespace ox::digital
