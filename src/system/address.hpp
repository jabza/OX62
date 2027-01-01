#pragma once
// A fixed address, in the words NetworkManager uses.
#include <string>

#include "common/bus.hpp"
#include "remote.hpp"

namespace ox::system {
struct FixedAddress {
    std::string ip;       // like "192.168.1.50" or "192.168.1.50/24"
    std::string gateway;  // may be empty
    std::string dns;      // empty: the gateway
};

// The IPv4 part of a profile, with its types: see variant(). Automatic when this isn't an address.
json ipv4_settings(const FixedAddress& address);
inline json automatic_ipv4() {
    return ipv4_settings({});
}

// The IPv6 part of a profile: only for the network itself. With a public address the radio could be reached
// from the internet, and what else is at home would have one too, so that a service's unit can't tell it from
// the internet. Everything on the internet that OX62 uses is also there with IPv4.
inline json ipv6_settings() {
    return {{"method", variant("s", "link-local")}};
}

// Whether two IPv4 parts come to the same. NetworkManager fills in much that we never set.
bool same_ipv4(const json& a, const json& b);
}  // namespace ox::system
