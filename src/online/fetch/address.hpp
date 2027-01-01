#pragma once
// Which addresses a site may have. A redirect, or a name that somebody else answers for, could lead to the
// router or another computer at home.
#include <sys/socket.h>

namespace ox::online {
// Whether this is on the internet, and not at home, in this radio or nowhere.
bool is_public(const sockaddr& address);
}  // namespace ox::online
