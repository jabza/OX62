#pragma once
// A fixed address, in the words NetworkManager uses.
#include <string>

#include "common/bus.hpp"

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

// Whether two IPv4 parts come to the same. NetworkManager fills in much that we never set.
bool same_ipv4(const json& a, const json& b);
}  // namespace ox::system
