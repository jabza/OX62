// The Radio service. `ox62-radio --key-up` only lets go of what the service may have left when it died: the
// Morse key, because a pin stays as it is, and a WR12 that is out of its bypass. systemd runs that after it.
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>

#include "common/log.hpp"
#include "radio.hpp"

static std::string from_environment(const char* name, const char* otherwise) {
    const char* value = std::getenv(name);
    return value ? value : otherwise;
}

// After a second without a word from us the chip opens its own bands again. Outside all of them it still
// can't send into a WR12 that may be out of its bypass.
static void leave_the_bands(const std::string& chip) {
    ox::chip::Wire wire(chip);
    for (const size_t word : std::array{ox::chip::word_hz_a, ox::chip::word_hz_b})
        wire.write_word(word, static_cast<uint32_t>(ox::radio::wr12_if_hz));
}

int main(int argc, char** argv) try {
    const std::string chip = from_environment("OX62_CHIP", "/dev/i2c-0");
    if (argc == 2 && std::string(argv[1]) == "--key-up") {
        const bool up = ox::chip::Pins(chip).key_up();
        const auto places = ox::radio::Wr12::places();
        // Side by side: a chip that hangs takes seconds, and systemd ends this after three.
        std::jthread leaves([&] {
            if (std::filesystem::exists(places.mark)) leave_the_bands(chip);
        });
        ox::radio::Wr12::put_back(places);
        return up ? 0 : 1;
    }
    ox::Loop loop;
    ox::Bus bus(loop);
    ox::Radio radio(bus, chip, from_environment("OX62_STREAM", "/dev/ttyS1"));
    return loop.run();
} catch (const std::exception& e) {
    ox::log_error(e.what());
    return 1;
}
