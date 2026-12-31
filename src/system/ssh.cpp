#include "ssh.hpp"

#include "files.hpp"

namespace ox::system {
void Ssh::turn(bool on, const std::string& address) {
    if (on && address.empty()) throw Refused("Join a network first.");
    if (on == on_) return;
    on_ = on;
    changed_();
    if (!on) {
        screen_.code("ssh", "", "", 0);
        return units_.stop("dropbear.service");
    }
    // Its unit makes the password.
    units_.start("dropbear.service", [this, address](bool ok) {
        const std::string password = ok ? read_line(place("/run/ssh/password")) : "";
        if (!on_) return;
        if (!password.empty()) return screen_.code("ssh", password, "root@" + address, 300);
        on_ = false;
        changed_();
        units_.stop("dropbear.service");
        screen_.tell("SSH couldn't be started.", "warn");
    });
}
}  // namespace ox::system
