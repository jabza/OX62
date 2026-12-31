// The very last thing before the power goes. systemd runs everything in system-shutdown when all else has
// stopped, with what it is doing as the first word. The chip holds the radio's power, so only it can switch
// off; told any earlier, it would cut Linux off in the middle of its work.
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>

#include "chip/wire.hpp"

int main(int argc, char** argv) {
    // On a restart the power has to stay.
    if (argc < 2 || std::string(argv[1]) != "poweroff") return 0;
    const char* chip = std::getenv("OX62_CHIP");
    // The chip can miss a command that comes right after its settings.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    return ox::chip::Wire(chip ? chip : "/dev/i2c-0").switch_off() ? 0 : 1;
}
