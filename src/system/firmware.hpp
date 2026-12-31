#pragma once
// The radio chip's own firmware, which Xiegu makes. Gets it from Xiegu's website and writes it to the chip.
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>

#include "bootloader.hpp"
#include "fetch.hpp"
#include "kept.hpp"
#include "screen.hpp"

namespace ox::system {
// Only what has been tried with OX62 is on this list, with the checksum of exactly that file. The chip itself
// takes any file, also one for another radio.
struct RadioFirmware {
    std::string version, file, checksum;
    size_t bytes;
    std::string where;  // the file it comes in, on Xiegu's website
    double where_bytes;
};
const RadioFirmware& right_firmware();

class Firmware {
public:
    struct Parts {
        ChipDevices devices;
        std::function<bool()>
            plugged_in;  // also when nobody knows, as with a chip that says nothing any more
        // Before the chip is written: whatever uses it lets go, whatever could be lost is saved. ready says
        // that's done.
        std::function<void(std::function<void(bool ready)>)> make_room;
        std::function<void()> back_to_normal;  // the chip is as it was
        std::function<void()> all_done;        // written: the power may go at any moment now
        std::chrono::milliseconds patience = std::chrono::seconds(5);
    };
    Firmware(Loop& loop, Kept& kept, Screen& screen, Parts parts, std::function<void()> changed,
             RadioFirmware right = right_firmware());
    ~Firmware();

    json status() const;
    // What Radio reads from the chip.
    void chip_says(const std::string& version);
    void install(bool write);  // first gets the file. Then, asked again with write, writes it
    void stop();
    bool writing() const { return writer_.joinable(); }

private:
    void download();
    void write(const std::string& firmware);
    void written(Written how);
    void finish(bool ok, const std::string& words);
    std::string file() const;
    std::string good_file() const;  // what's in it, when it's right

    Loop& loop_;
    Kept& kept_;
    Screen& screen_;
    const Parts parts_;
    std::function<void()> changed_;
    const RadioFirmware right_;
    std::string on_chip_;
    std::unique_ptr<Fetch> fetch_;
    std::thread writer_;
    std::atomic<bool> written_ = false;
    bool was_unfinished_ = false;
    Progress progress_;
};
}  // namespace ox::system
