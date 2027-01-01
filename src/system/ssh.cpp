#include "ssh.hpp"

#include <filesystem>

#include "files.hpp"

namespace ox::system {
constexpr const char* unit = "dropbear.service";

// Its unit looks for this file, and makes the password.
static void allow_root(bool on) {
    const std::string file = place("/run/ssh-root");
    std::error_code none;
    if (on) return write_file(file, "", 0600);
    std::filesystem::remove(file, none);
}

void Ssh::turn(bool on, const std::string& address) {
    if (on && address.empty()) throw Refused("Join a network first.");
    if (on == on_) return;
    allow_root(false);
    on_ = on;
    root_ = false;
    changed_();
    if (on) return units_.start(unit, [this, address](bool ok) { started(ok, address); });
    screen_.code("ssh", "", "", 0);
    units_.stop(unit);
}

void Ssh::let_root_in(bool on, const std::string& address) {
    if (!on_) throw Refused("Turn SSH on first.");
    if (on == root_) return;
    allow_root(on);
    root_ = on;
    changed_();
    // This also ends what is open, so that root is really gone when it's turned off.
    units_.restart(unit, [this, address](bool ok) { started(ok, address); });
}

void Ssh::show(const std::string& address) {
    if (!on_) throw Refused("Turn SSH on first.");
    screen_.code("ssh", read_line(place("/run/ssh/password")), "ox62@" + address, 300, root_);
}

void Ssh::started(bool ok, const std::string& address) {
    if (!on_) return;
    if (ok && !read_line(place("/run/ssh/password")).empty()) return show(address);
    turn(false, "");
    screen_.tell("SSH couldn't be started.", "warn");
}
}  // namespace ox::system
