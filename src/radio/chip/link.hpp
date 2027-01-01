#pragma once
// The link to the radio chip.
//
// OX62_CHIP says where the chip's settings are written: /dev/i2c-0, or unix:PATH for the pretend chip.
// OX62_STREAM says where its packets come from: /dev/ttyS1, or the pretend chip's pseudo-terminal.
//
// The pretend chip listens on a SOCK_SEQPACKET unix socket. Each message is one transfer, answered by one
// message. The service opens two connections, one for the settings and one for the pins, so that a slow
// transfer never holds up the Morse key.
//
//   write   'W' address-high address-low data...          'A', or 'N' when the chip doesn't answer
//   read    'R' address-high address-low count (16 bits,  'A' data..., or 'N'
//           low byte first)
//   pin     'G' line value: line 203 is the Morse key     'A'
//           (0 = down), 204 the chip's reset (1 = held),
//           138 the USB cable's serial line (1 = Linux),
//           value 0 or 1
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "calibration.hpp"
#include "common/loop.hpp"
#include "press.hpp"
#include "stream.hpp"
#include "wire.hpp"
#include "words.hpp"

namespace ox::chip {
using Clock = std::chrono::steady_clock;

// Two threads: one that writes what the service wants the chip to do, again and again, and one that reads the
// chip's packets. I2C can stand still for a second, so it can't be on the thread that reads.
//
// The chip never says what its settings are, and it wants the whole set again every second or so. So the
// first thread keeps the last thing asked for and writes that, whatever else happens. After a pause of its
// own that was too long it begins anew, because the chip may have its own table of bands again (wire.hpp).
class Link {
public:
    struct Status {
        bool up = false;                 // the chip answers and has its settings
        bool gone = false;               // it has not answered for a minute
        std::string firmware;            // like "1.0.8"
        std::optional<Block> block;      // the calibration as it was before we wrote
        uint64_t pressed = 0;            // the number of the press that is on the chip, 0 for none
        uint64_t failed = 0;             // the number of the last press that could not be put there
        std::optional<BandTable> table;  // what the chip's own table of bands is now, when that is known
        std::optional<BandTable> tried;  // the last one we were done with, also when it could not be written
        bool spoiled = false;  // a write went wrong and the calibration couldn't be put right, so no power
        bool operator==(const Status&) const = default;
    };
    struct Events {
        std::function<void(const Status&)> changed;  // answer the first "up" with set()
        std::function<void(const Packet&)> packet;
        std::function<void()> silent;  // no packet for 300 ms, and again every 300 ms
    };

    // Both call back on the loop.
    // copy_path is where the calibration is kept as it was before we ever wrote, until the radio is switched
    // off.
    Link(Loop& loop, std::string chip_path, std::string stream_path, Pins& pins, Events events,
         std::string copy_path = "");
    ~Link() { stop(); }
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    void start();
    // Whether to reset a chip that doesn't answer. Not one that may be without its firmware, waiting to get
    // it. Once it answers it may again.
    void may_reset(bool may) { may_reset_ = may; }
    // Lets go of the chip altogether, for the firmware updater. Nothing is sent or read until start().
    void stop();

    // What the chip is to do from now on. Before the first call nothing is written. The table is only written
    // while the chip says that it receives, once it was wanted for half a second or a press waits for it.
    // The number it returns says in written() when the words are on the chip; Status says so for the table.
    uint64_t set(const Words& words, const BandTable& table);
    uint64_t written() const { return written_; }
    // When a transfer last failed. What it was about may or may not be on the chip.
    Clock::time_point last_failure() const { return last_failure_; }

    // Puts a press on the chip, after everything set() was given. It comes off by itself at `until`, so a
    // service that hangs stops sending. Answers the press's number, for Status.
    uint64_t press(const Press& press, Clock::time_point until);
    void hold(Clock::time_point until);
    void let_go() { press({}, {}); }

    // Sends the whole set again now.
    void again();
    // Holds the chip's reset for a moment. The only way to end what it sends when it listens to nothing else.
    void restart_chip();
    // Has the chip cut the radio's power, now.
    void cut_the_power();

private:
    struct Held {
        Press press;
        uint64_t number = 0;
    };
    struct Wanted {
        uint64_t number = 0;  // 0: nothing was set yet
        Words words{};
        BandTable table;
        Clock::time_point table_since;
        Held held;
        Clock::time_point held_until;
    };

    void write_thread();
    void pulse_reset();
    bool bring_up();
    bool work();
    void step(const Wanted& w);
    void release();
    Words send_wanted(const Wanted& w);
    void send(const Words& words, bool only_changes);
    void press_now(const Held& held);
    Clock::time_point next_step(const Wanted& w) const;

    bool table_settled(const Wanted& w) const { return status_.tried == w.table; }
    Clock::time_point table_time(const Wanted& w) const;
    bool packets_come() const;
    bool just_sent() const;
    std::optional<Block> calibration();
    std::optional<Block> before_us(const std::optional<Block>& now) const;
    void look_at_the_table();
    void write_table(const BandTable& table);
    const char* put_table(const BandTable& table);

    bool wait(Millis time);  // false when it is time to stop
    void tell();

    void read_thread();
    void took(const Packet& packet);
    template <class Fn>
    void on_loop(Fn fn);

    Loop& loop_;
    Pins& pins_;
    const Events events_;
    const std::string stream_path_, copy_path_;
    uint64_t run_ = 0;  // so that news from before a stop() is thrown away
    uint64_t sets_ = 0, presses_ = 0;

    std::mutex mutex_;
    std::condition_variable wake_;
    Wanted wanted_;
    bool changed_ = false, again_ = false, came_back_ = false, restart_ = false, cut_ = false;
    std::atomic<bool> stop_ = true;
    std::atomic<bool> may_reset_ = true;

    std::atomic<uint64_t> written_ = 0;
    std::atomic<Clock::time_point> last_sending_{};  // when the chip last transmitted, or could have
    std::atomic<Clock::time_point> last_packet_{};
    std::atomic<Clock::time_point> last_failure_{};
    // The reader could open the packets' line, or nobody has it. False while the firmware updater does.
    std::atomic<bool> ours_ = false;

    // Only the write thread uses these.
    Wire wire_;
    Status status_, told_;
    // As the chip was before we wrote. Kept when the link begins anew, or our own spoiled one would be taken
    // for the factory's.
    std::optional<Block> first_;
    std::optional<BandTable> found_;  // the table that was on the chip, until we write one
    bool spoiled_ = false;
    Press on_;  // the press that is on the chip now
    Words sent_{};
    Clock::time_point refused_at_;  // when the table could not be written
    Clock::time_point all_due_;     // when the whole set goes again
    Clock::time_point answered_;

    std::thread writer_, reader_;
};
}  // namespace ox::chip
