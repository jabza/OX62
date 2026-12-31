#include "agent.hpp"

#include <system_error>

#include "common/log.hpp"
#include "remote.hpp"

namespace ox::system {
Agent::Agent(Bus& bus, const std::string& path, std::string interface, OnCall fn)
    : interface_(std::move(interface)), fn_(std::move(fn)) {
    const int r = sd_bus_add_object(bus.raw(), &slot_, path.c_str(), on_message, this);
    if (r < 0) throw std::system_error(-r, std::generic_category(), path);
}

int Agent::on_message(sd_bus_message* m, void* data, sd_bus_error* error) noexcept {
    auto* self = static_cast<Agent*>(data);
    const char *interface = sd_bus_message_get_interface(m), *member = sd_bus_message_get_member(m);
    if (!interface || !member || self->interface_ != interface) return 0;
    try {
        return self->fn_(member, read_message(m), m, error);
    } catch (const std::exception& e) {
        log_error(self->interface_ + " " + member + ": " + e.what());
        return sd_bus_error_set(error, SD_BUS_ERROR_FAILED, "It didn't work");
    }
}
}  // namespace ox::system
