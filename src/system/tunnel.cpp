#include "tunnel.hpp"

#include <filesystem>

#include "common/log.hpp"
#include "files.hpp"

namespace ox::system {
Tunnel::Tunnel(Settings& settings, Client& keeper, Units& units)
    : settings_(settings), keeper_(keeper), units_(units) {
    settings_.on("tunnel.on", [this](const std::string&, const json&) { look(); });
    keeper_.follow("secrets", [this](const json&) { look(); });
}

void Tunnel::look() {
    if (!settings_.get("tunnel.on", false)) {
        if (key_.empty()) return;
        key_.clear();
        units_.stop("tunnel.service");
        std::error_code e;
        std::filesystem::remove(place("/run/tunnel-key"), e);
        return;
    }
    keeper_.change("secret", {{"name", "tunnel.key"}}, [this](const Answer& a) {
        if (!a.ok) return;  // Settings has stopped, and the tunnel needn't
        const std::string key = a.value.is_string() ? a.value.get<std::string>() : "";
        if (key == key_ || !settings_.get("tunnel.on", false)) return;
        key_ = key;
        if (key.empty()) return units_.stop("tunnel.service");
        try {
            write_file(place("/run/tunnel-key"), key + "\n", 0600);
        } catch (const std::exception& e) {
            log_error(std::string("The tunnel: ") + e.what());
            return key_.clear();
        }
        units_.restart("tunnel.service");
    });
}
}  // namespace ox::system
