#pragma once
// The two ways into the radio chip: its settings over I2C, and three pins. With a path that starts with unix:
// both go to the pretend chip instead (the messages are described in link.hpp).
//
// There are only calls for what may be sent. What must never be sent (writing the calibration for good,
// restarting into the updater, the calibration bit) has none.
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "calibration.hpp"
#include "press.hpp"
#include "words.hpp"

namespace ox::chip {
class Wire {
public:
    explicit Wire(std::string path) : path_(std::move(path)) {}
    ~Wire() { close(); }
    Wire(const Wire&) = delete;
    Wire& operator=(const Wire&) = delete;

    // Each is tried three times. False when the chip didn't take it.
    bool write_word(size_t number, uint32_t word);
    bool write_words(const Words& words);
    bool write_block(const Block& block);  // into the chip's memory only
    bool reset_agc() { return command(0x8002); }
    bool tune_atu() { return command(0x8004); }
    bool switch_off();  // the last thing before the power goes

    bool ready();
    std::optional<std::string> firmware();  // like "1.0.8"
    std::optional<Block> read_block();

    // Whether a transfer failed since this was last asked, even if another try got it through.
    bool stumbled() { return std::exchange(stumbled_, false); }
    void close();

private:
    bool open();
    bool command(uint16_t number);
    bool write(uint16_t address, std::span<const uint8_t> data);
    bool read(uint16_t address, std::span<uint8_t> data);
    bool transfer(uint16_t address, std::span<const uint8_t> out, std::span<uint8_t> in);

    std::string path_;
    int fd_ = -1;
    bool stumbled_ = false;
};

// Safe to use from any thread. When the program dies the pins stay as they were, which is why the service's
// unit runs `ox62-radio --key-up` after it.
class Pins {
public:
    explicit Pins(std::string chip_path) : path_(std::move(chip_path)) {}
    ~Pins();
    Pins(const Pins&) = delete;
    Pins& operator=(const Pins&) = delete;

    bool key_down(const Press& press);  // only with a press that is for Morse
    bool key_up();
    // The key goes up first: with it down, the chip would come out of its reset in the updater.
    bool hold_in_reset(bool held);
    bool usb_serial(bool to_linux);
    // Lets somebody else use the pins, until the next call.
    void close();

private:
    bool open();
    bool set(int line, bool value);

    std::string path_;
    std::mutex mutex_;
    int fd_ = -1;
};
}  // namespace ox::chip
