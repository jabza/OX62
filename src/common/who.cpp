#include "who.hpp"

#include <algorithm>

namespace ox {
void only_from(const std::vector<std::string>& users, const Caller& caller) {
    // `ox62` alone is who logs in on the radio.
    const bool ours = caller.user.empty() || caller.user.starts_with("ox62");
    if (ours && std::find(users.begin(), users.end(), caller.user) == users.end())
        throw Refused("That isn't for this program.");
}

void not_from_mcp(const Caller& caller) {
    if (caller.user == "ox62-mcp")
        throw Refused("MCP can't do this. It's for the person who uses the radio.");
}

bool from_web(const json& args, const Caller& caller) {
    return caller.user == "ox62-web" || (args.is_object() && args.value("user", json()) == "ox62-web");
}
}  // namespace ox
