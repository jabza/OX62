#include "address.hpp"

#include <netinet/in.h>

#include <cstdint>
#include <cstring>

namespace ox::online {
namespace {
struct Network {
    uint32_t begins;
    int bits;
};
// What isn't on the internet, by IANA's list of special addresses.
constexpr Network not_public[] = {
    {0x00000000, 8},   // this network
    {0x0a000000, 8},   // at home
    {0x64400000, 10},  // behind a provider
    {0x7f000000, 8},   // this radio
    {0xa9fe0000, 16},  // without a router
    {0xac100000, 12},  // at home
    {0xc0000000, 24},  // for protocols
    {0xc0000200, 24},  // for examples
    {0xc0586300, 24},  // was for IPv6
    {0xc0a80000, 16},  // at home
    {0xc6120000, 15},  // for measuring
    {0xc6336400, 24},  // for examples
    {0xcb007100, 24},  // for examples
    {0xe0000000, 3},   // to several at once, and not given out
};

bool is_public4(uint32_t address) {
    for (const Network& n : not_public)
        if ((address ^ n.begins) >> (32 - n.bits) == 0) return false;
    return true;
}

uint32_t four(const uint8_t* at) {
    return uint32_t{at[0]} << 24 | uint32_t{at[1]} << 16 | uint32_t{at[2]} << 8 | at[3];
}

bool is_public6(const in6_addr& address) {
    const uint8_t* a = address.s6_addr;
    static const uint8_t translated[12] = {0, 0x64, 0xff, 0x9b};
    if (std::memcmp(a, translated, sizeof translated) == 0) return is_public4(four(a + 12));
    // Only 2000::/3 is given out. In it are some that lead to an IPv4 address, or are for examples.
    if (a[0] >> 5 != 1) return false;
    if (a[0] == 0x20 && a[1] == 0x02) return is_public4(four(a + 2));
    const bool special = a[0] == 0x20 && a[1] == 0x01 && a[2] < 2;
    const bool example = four(a) == 0x20010db8 || (four(a) >> 12) == 0x3fff0;
    return !special && !example;
}
}  // namespace

bool is_public(const sockaddr& address) {
    if (address.sa_family == AF_INET)
        return is_public4(ntohl(reinterpret_cast<const sockaddr_in&>(address).sin_addr.s_addr));
    if (address.sa_family == AF_INET6)
        return is_public6(reinterpret_cast<const sockaddr_in6&>(address).sin6_addr);
    return false;
}
}  // namespace ox::online
