#pragma once
// Keeps the list of what must never be in a fault report: who and where you are, your passwords and your
// networks.
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"

namespace ox::system {
class Privacy {
public:
    Privacy(Settings& settings, Client& keeper);
    // After a network was joined, or anything else that isn't a setting.
    void look();

private:
    Settings& settings_;
    Client& keeper_;
    std::map<std::string, std::string> secrets_;
    bool settings_known_ = false, secrets_known_ = false;
    int asked_ = 0;  // for a password, and not answered yet
};
}  // namespace ox::system
