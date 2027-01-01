#pragma once
// D-Bus sees who asks and at which door, but not which action, which setting or for whom. What depends on
// those is looked at here. The whole of it is in docs/services.md, "Who may ask whom".
#include <string>
#include <vector>

#include "bus.hpp"

namespace ox {
// For an action that isn't for everyone D-Bus lets through its door. Give Linux users, like "ox62-radio". Two
// always pass. System is root, which can read and write every file anyway, and in the tests anything that
// isn't one of ours is a person trying things on a computer.
void only_from(const std::vector<std::string>& users, const Caller& caller);

// For what would move something armed (Call CQ, the beacon), change what a person hears or has open, or tell
// MCP what it has no need for.
void not_from_mcp(const Caller& caller);

// Whether somebody on the web page is behind it. The Web server asks for itself, and Display says `user` when
// a page has pressed one of its buttons. Such a person may not change what is kept for the radio itself.
bool from_web(const json& args, const Caller& caller);
}  // namespace ox
