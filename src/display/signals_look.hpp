#pragma once
// The settings that say how signals and colours look, as Signals and the theme want them.
#include "services.hpp"
#include "signals.hpp"

namespace ox {
SignalsLook signals_look(const Services& services);
OwnColours own_colours(const Services& services);
}  // namespace ox
