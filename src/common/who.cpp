#include "who.hpp"

#include <algorithm>

namespace ox {
void only_from(const std::vector<std::string>& users, const Caller& caller) {
    // `ox62` alone is who logs in on the radio.
    const bool ours = caller.user.empty() || caller.user.starts_with("ox62");
    if (ours && std::find(users.begin(), users.end(), caller.user) == users.end())
        throw Refused("That isn't for this program.");
}
}  // namespace ox
