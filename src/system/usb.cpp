#include "usb.hpp"

#include <filesystem>

#include "files.hpp"

namespace ox::system {
namespace {
// The X6200's own Wi-Fi and Bluetooth, which are one chip on its inner USB.
constexpr const char* built_in_chip = "0bda:d723";
}  // namespace

Plugged adapter_of(const std::string& kind, const std::string& name) {
    std::error_code e;
    auto folder = std::filesystem::canonical(place("/sys/class/" + kind + "/" + name + "/device"), e);
    if (e) return {"built_in", "Built-in"};
    // The adapter is one part of the USB device; its numbers are a folder up.
    if (!std::filesystem::exists(folder / "idVendor")) folder = folder.parent_path();
    const std::string vendor = read_line(folder / "idVendor"), product = read_line(folder / "idProduct");
    if (vendor.empty() || vendor + ":" + product == built_in_chip) return {"built_in", "Built-in"};
    std::string label = read_line(folder / "product");
    if (const std::string maker = read_line(folder / "manufacturer"); !maker.empty())
        label = maker + (label.empty() ? "" : " " + label);
    return {vendor + ":" + product, label.empty() ? "Plugged in" : label};
}
}  // namespace ox::system
