#include "privacy.hpp"

#include <filesystem>
#include <sstream>

#include "common/log.hpp"
#include "faults.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
// Names and passwords out of NetworkManager's own files.
void add_networks(std::vector<std::string>& words) {
    std::error_code e;
    for (const auto& entry :
         std::filesystem::directory_iterator(place("/var/lib/NetworkManager/system-connections"), e)) {
        std::istringstream file(read_file(entry.path()));
        for (std::string line; std::getline(file, line);)
            for (const char* start : {"id=", "ssid=", "psk=", "password="})
                if (line.starts_with(start)) words.push_back(line.substr(std::string(start).size()));
    }
}
}  // namespace

Privacy::Privacy(Settings& settings, Client& keeper) : settings_(settings), keeper_(keeper) {
    settings_.when_ready([this] {
        settings_known_ = true;
        look();
    });
    settings_.on("me.", [this](const std::string&, const json&) { look(); });
    keeper_.follow("secrets", [this](const json& set) {
        if (!set.is_object()) return;
        secrets_known_ = true;
        for (const auto& [name, there] : set.items()) {
            ++asked_;
            keeper_.change("secret", {{"name", name}}, [this, name = name](const Answer& a) {
                --asked_;
                // When Settings has gone, the one from before stays private.
                if (a.ok) secrets_[name] = a.value.is_string() ? a.value.get<std::string>() : "";
                if (!a.ok) secrets_known_ = secrets_known_ && secrets_.contains(name);
                look();
            });
        }
        look();
    });
}

void Privacy::look() {
    // The list of the last time is on the card. Half a new one would be worse.
    if (!settings_known_ || !secrets_known_ || asked_) return;
    std::vector<std::string> words;
    for (const char* name : {"me.call", "me.name", "me.grid"})
        words.push_back(settings_.get(name, std::string()));
    for (const auto& [name, value] : secrets_) words.push_back(value);
    add_networks(words);
    try {
        keep_private_words(words);
    } catch (const std::exception& e) {
        log_warning(e.what());
    }
}
}  // namespace ox::system
