// The Radio service. `ox62-radio --key-up` only lets go of the Morse key: systemd runs that after the
// service, because a pin stays as it is when the program that set it dies.
#include <cstdlib>
#include <string>

#include "common/log.hpp"
#include "radio.hpp"

static std::string from_environment(const char* name, const char* otherwise) {
    const char* value = std::getenv(name);
    return value ? value : otherwise;
}

int main(int argc, char** argv) try {
    const std::string chip = from_environment("OX62_CHIP", "/dev/i2c-0");
    if (argc == 2 && std::string(argv[1]) == "--key-up") return ox::chip::Pins(chip).key_up() ? 0 : 1;
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::Radio radio(bus, chip, from_environment("OX62_STREAM", "/dev/ttyS1"));
    return loop.run();
} catch (const std::exception& e) {
    ox::log_error(e.what());
    return 1;
}
