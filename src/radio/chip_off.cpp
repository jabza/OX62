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
    ox::chip::Wire wire(chip ? chip : "/dev/i2c-0");
    bool heard = false;
    // The chip can miss a command that comes right after its settings, and nothing else would switch it off.
    for (int i = 0; i < 20; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        heard |= wire.switch_off();
    }
    return heard ? 0 : 1;
}
