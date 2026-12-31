#pragma once
#include <string>
#include <vector>

#include "bus.hpp"

namespace ox {
// For an action that isn't for everyone D-Bus lets through its door: it can't see which action it is. Give
// Linux users, like "ox62-radio". Two always pass. System is root, which can read and write every file
// anyway, and in the tests anything that isn't one of ours is a person trying things on a computer.
void only_from(const std::vector<std::string>& users, const Caller& caller);
}  // namespace ox
