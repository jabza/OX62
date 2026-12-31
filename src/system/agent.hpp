#pragma once
// An object of ours that other programs call: NetworkManager and BlueZ ask it for passwords and codes.
#include <systemd/sd-bus.h>

#include <functional>
#include <string>

#include "common/bus.hpp"

namespace ox::system {
class Agent {
public:
    // Answers with sd_bus_reply_method_return() or sd_bus_error_set(). Returning 1 without either answers
    // later, or never.
    using OnCall = std::function<int(const std::string& member, const json& values, sd_bus_message* call,
                                     sd_bus_error* error)>;

    Agent(Bus& bus, const std::string& path, std::string interface, OnCall fn);
    ~Agent() { sd_bus_slot_unref(slot_); }
    Agent(const Agent&) = delete;
    Agent& operator=(const Agent&) = delete;

private:
    static int on_message(sd_bus_message*, void*, sd_bus_error*) noexcept;
    std::string interface_;
    OnCall fn_;
    sd_bus_slot* slot_ = nullptr;
};
}  // namespace ox::system
