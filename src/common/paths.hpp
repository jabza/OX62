#pragma once
// Every place OX62 reads or writes. OX62_ROOT puts them all under another folder, for the tests and the
// pretend radio.
#include <string>

namespace ox::paths {
std::string data(const std::string& name);   // /data/ox62/NAME: kept between starts and updates
std::string run(const std::string& name);    // /run/ox62/NAME: gone when the radio switches off
std::string share(const std::string& name);  // /usr/share/ox62/NAME: part of the system, read-only
std::string keyring();                       // the certificate that says a download is OX62's own
}  // namespace ox::paths
