#include "address.hpp"

#include <arpa/inet.h>

#include "remote.hpp"

namespace ox::system {
namespace {
bool is_ipv4(const std::string& text) {
    in_addr a;
    return inet_pton(AF_INET, text.c_str(), &a) == 1 && a.s_addr != 0;
}

const json& value_of(const json& settings, const char* name) {
    static const json nothing;
    const auto it = settings.find(name);
    return it == settings.end() ? nothing : it->at(1);
}
}  // namespace

json ipv4_settings(const FixedAddress& address) {
    const size_t slash = address.ip.find('/');
    const std::string ip = address.ip.substr(0, slash);
    // Nearly every home uses 24, so it needn't be typed.
    const int prefix = slash == std::string::npos ? 24 : std::atoi(address.ip.c_str() + slash + 1);
    if (!is_ipv4(ip) || prefix < 1 || prefix > 32) return {{"method", variant("s", "auto")}};

    json out = {{"method", variant("s", "manual")},
                {"address-data", variant("aa{sv}", json::array({{{"address", variant("s", ip)},
                                                                 {"prefix", variant("u", prefix)}}}))}};
    if (is_ipv4(address.gateway)) out["gateway"] = variant("s", address.gateway);
    const std::string& dns = is_ipv4(address.dns) ? address.dns : address.gateway;
    if (is_ipv4(dns)) out["dns-data"] = variant("as", json::array({dns}));
    return out;
}

bool same_ipv4(const json& a, const json& b) {
    if (value_of(a, "method") != value_of(b, "method")) return false;
    if (value_of(a, "method") != "manual") return true;
    for (const char* name : {"address-data", "gateway", "dns-data"})
        if (value_of(a, name) != value_of(b, name)) return false;
    return true;
}
}  // namespace ox::system
