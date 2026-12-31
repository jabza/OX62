#include "paths.hpp"

#include <cstdlib>

namespace ox::paths {
static std::string root() {
    const char* r = std::getenv("OX62_ROOT");
    return r ? r : "";
}
std::string data(const std::string& name) {
    return root() + "/data/ox62/" + name;
}
std::string run(const std::string& name) {
    return root() + "/run/ox62/" + name;
}
std::string share(const std::string& name) {
    return root() + "/usr/share/ox62/" + name;
}
std::string keyring() {
    return root() + "/etc/rauc/keyring.pem";
}
}  // namespace ox::paths
