#pragma once
// What MCP may not do, though it's on the Listen door.
#include "bus.hpp"

namespace ox {
// For an action that would move something armed (Call CQ, the beacon), or change what a person hears or has
// open.
inline void not_from_mcp(const Caller& caller) {
    if (caller.user == "ox62-mcp")
        throw Refused("MCP can't do this. It's for the person who uses the radio.");
}
}  // namespace ox
