#pragma once
// The two ways into the radio chip: its settings over I2C, and three pins. With a path that starts with unix:
// both go to the pretend chip instead (the messages are described in link.hpp).
//
// There are only calls for what may be sent. What must never be sent (writing the calibration for good,
// restarting into the updater, the calibration bit) has none.
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "calibration.hpp"
#include "key_guard.hpp"
#include "press.hpp"
#include "words.hpp"

namespace ox::chip {
// After a pause this long in what we say, nothing is taken for granted: the chip gets all of it again, and
// its table of bands is looked at first, as at the start. Its packets wouldn't tell us.
constexpr std::chrono::milliseconds forgets_after{1000};

class Wire {
public:
    using Clock = std::chrono::steady_clock;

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
    // Nothing got through for so long that the chip may have forgotten its table by now.
    bool silent() const { return Clock::now() - last_ > forgets_after; }
    // Whether something got through after such a silence since this was last asked.
    bool forgot() { return std::exchange(forgot_, false); }
    void close();

private:
    bool open();
    bool command(uint16_t number);
    bool write(uint16_t address, std::span<const uint8_t> data);
    bool read(uint16_t address, std::span<uint8_t> data);
    bool transfer(uint16_t address, std::span<const uint8_t> out, std::span<uint8_t> in);
    bool put_through(uint16_t address, std::span<const uint8_t> out, std::span<uint8_t> in);

    std::string path_;
    int fd_ = -1;
    bool stumbled_ = false, forgot_ = false;
    Clock::time_point last_{};
};

// Safe to use from any thread. When the program dies the pins stay as they were, which is why the key has a
// guard, and why the service's unit runs `ox62-radio --key-up` after it.
class Pins {
public:
    explicit Pins(std::string chip_path) : path_(std::move(chip_path)) {}
    ~Pins();
    Pins(const Pins&) = delete;
    Pins& operator=(const Pins&) = delete;

    // Whoever is going to press the key begins with this.
    void watch_the_key() { guard_ = std::make_unique<KeyGuard>(let_go()); }
    // Only with a press that is for Morse, and only while the guard watches. It has to hear still_down()
    // every KeyGuard::news_every, or it lets go.
    bool key_down(const Press& press);
    void still_down();
    bool key_up();
    // The key goes up first: with it down, the chip would come out of its reset in the updater.
    bool hold_in_reset(bool held);
    bool usb_serial(bool to_linux);
    // Lets somebody else use the pins, until the next call.
    void close();

private:
    bool open();
    bool set(int line, bool value);
    KeyGuard::LetGo let_go() const;

    std::string path_;
    std::mutex mutex_;
    int fd_ = -1;
    std::unique_ptr<KeyGuard> guard_;
};
}  // namespace ox::chip
