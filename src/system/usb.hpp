#pragma once
// What is plugged into the USB socket, as Linux shows it in /sys.
#include <optional>
#include <string>

namespace ox::system {
struct Plugged {
    std::string id;     // "built_in", or its USB numbers, like "0bda:c811"
    std::string label;  // its maker's words
};

// Which adapter a network interface ("wlan0") or a Bluetooth one ("hci0") belongs to. kind: "net" or
// "bluetooth".
Plugged adapter_of(const std::string& kind, const std::string& name);
}  // namespace ox::system
