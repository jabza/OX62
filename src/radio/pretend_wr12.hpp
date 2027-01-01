#pragma once
// Only for the tests: a WR12 on a pseudo-terminal, with its USB id in a folder that stands in for /sys. It
// answers as the real one does, writes down what it was told, and can be given every bad habit that OpenX6X00
// met or feared. What nobody has measured is as bad as it could be: pulled out while it receives, its relay
// stays where it is.
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <termios.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "wr12.hpp"

namespace ox::radio {
class PretendWr12 {
public:
    using Clock = std::chrono::steady_clock;
    struct Event {
        Clock::time_point time;
        std::string command;
        std::string answer;  // empty: none
        bool out;            // its relay, after this
    };
    struct Relay {
        Clock::time_point time;
        bool out;
    };
    // A command that begins like `command`, with times 0 for every one of them. It never answers it when
    // after_ms is -1. done: it does what it's told all the same.
    struct Habit {
        std::string command;
        int times = 0;
        std::string answer = "OK";
        int after_ms = 0;
        bool done = true;
        bool pulled_out = false;  // in the middle of it, instead of an answer
        bool hangs = false;       // hears and says nothing from here on
        bool leaves = false;      // its relay goes out of its bypass over it, whatever it is
    };

    // root is what OX62_ROOT is for the program.
    explicit PretendWr12(const std::string& root) : tty_(root + "/sys/class/tty/"), dev_(root + "/dev/") {
        std::filesystem::create_directories(tty_);
        std::filesystem::create_directories(dev_);
    }
    ~PretendWr12() { pull_out(); }

    // ---- What a test does with it

    void plug_in(const std::string& port = "ttyACM0", const std::string& serial = "WR12-1") {
        pull_out();
        port_ = port;
        master_ = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (master_ < 0 || ::grantpt(master_) != 0 || ::unlockpt(master_) != 0) std::abort();
        // Held open here as well, or it breaks each time the other side closes it.
        other_end_ = ::open(::ptsname(master_), O_RDWR | O_NOCTTY | O_CLOEXEC);
        termios raw{};
        ::tcgetattr(other_end_, &raw);
        ::cfmakeraw(&raw);
        ::tcsetattr(other_end_, TCSANOW, &raw);
        {
            std::lock_guard lock(mutex_);
            // New power, and it starts in its bypass. After a hiccup of the cable it had power all the time.
            if (!std::exchange(hiccup_, false)) move(false);
            hangs_ = false;
        }
        std::filesystem::remove(dev_ + port);
        std::filesystem::create_symlink(::ptsname(master_), dev_ + port);
        add_id(tty_ + port, "0483", "5740", serial);
        stop_ = false;
        thread_ = std::thread([this] { run(); });
    }
    void pull_out() {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
        gone();
    }
    // Its USB stumbles: gone, and back a moment later with its relay as it was.
    void hiccup(const std::string& port, std::chrono::milliseconds time) {
        pull_out();
        {
            std::lock_guard lock(mutex_);
            hiccup_ = true;
        }
        std::this_thread::sleep_for(time);
        plug_in(port);
    }
    void has(const Habit& habit) {
        std::lock_guard lock(mutex_);
        habits_.push_back(habit);
    }
    void behaves() {
        std::lock_guard lock(mutex_);
        habits_.clear();
        hangs_ = false;
    }
    std::atomic<bool> echoes = false, only_cr = false, endless = false;
    // Called the moment it leaves its bypass.
    std::function<void()> leaves = [] {};

    // Some other device with a USB id, a GPS for one.
    static void other_device(const std::string& root, const std::string& port, const std::string& vendor,
                             const std::string& product, const std::string& serial) {
        add_id(root + "/sys/class/tty/" + port, vendor, product, serial);
    }

    // ---- What it was told

    bool out() const {
        std::lock_guard lock(mutex_);
        return out_;
    }
    int64_t hz() const {
        std::lock_guard lock(mutex_);
        return hz_;
    }
    bool plugged_in() const { return master_ >= 0; }
    // A person takes it out of the antenna line. Where its relay is doesn't matter any more.
    void out_of_the_line() {
        std::lock_guard lock(mutex_);
        move(false);
    }
    // Every time its relay moved, with when it began to.
    std::vector<Relay> relay() const {
        std::lock_guard lock(mutex_);
        return relay_;
    }
    std::vector<Event> events() const {
        std::lock_guard lock(mutex_);
        return events_;
    }
    size_t count() const {
        std::lock_guard lock(mutex_);
        return events_.size();
    }
    size_t count(const std::string& command, size_t from = 0) const {
        std::lock_guard lock(mutex_);
        size_t n = 0;
        for (size_t i = from; i < events_.size(); ++i) n += events_[i].command.starts_with(command);
        return n;
    }

private:
    static void add_id(const std::string& folder, const std::string& vendor, const std::string& product,
                       const std::string& serial) {
        std::filesystem::create_directories(folder + "/device");
        std::ofstream(folder + "/idProduct") << product << "\n";
        std::ofstream(folder + "/serial") << serial << "\n";
        std::ofstream(folder + "/product") << "STM32 Virtual ComPort\n";
        std::ofstream(folder + "/idVendor") << vendor << "\n";
    }

    void gone() {
        if (master_ < 0) return;
        std::filesystem::remove_all(tty_ + port_);
        std::filesystem::remove(dev_ + port_);
        ::close(master_);
        ::close(other_end_);
        master_ = other_end_ = -1;
    }

    void run() {
        std::string line;
        auto answered = Clock::time_point{};
        while (!stop_) {
            if (endless) {
                std::string dump;
                while (dump.size() < 2000) dump += "REG 05 = 1F OK\r\n";
                if (::write(master_, dump.data(), dump.size()) < 0) std::this_thread::yield();
            }
            pollfd p{master_, POLLIN, 0};
            if (::poll(&p, 1, endless ? 1 : 10) <= 0 || !(p.revents & POLLIN)) continue;
            char bytes[256];
            const ssize_t n = ::read(master_, bytes, sizeof bytes);
            for (ssize_t i = 0; i < n; ++i) {
                if (bytes[i] == '\r') continue;
                if (bytes[i] != '\n') {
                    line += bytes[i];
                    continue;
                }
                const std::string command = std::exchange(line, "");
                // It doesn't hear what comes this soon after it said something.
                const bool deaf = Clock::now() - answered < std::chrono::milliseconds(2);
                if (!told(command, deaf)) return gone();
                answered = answered_;
            }
        }
    }

    // Whether it moved. With the lock held.
    bool move(bool out) {
        if (out_ == out) return false;
        out_ = out;
        relay_.push_back({Clock::now(), out});
        return true;
    }

    // False when it was pulled out over this.
    bool told(const std::string& command, bool deaf) {
        Habit habit{command};
        bool left = false;
        {
            std::lock_guard lock(mutex_);
            for (auto it = habits_.begin(); it != habits_.end(); ++it)
                if (command.starts_with(it->command)) {
                    habit = *it;
                    if (it->times && !--it->times) habits_.erase(it);
                    break;
                }
            hangs_ = hangs_ || habit.hangs;
            if (deaf || hangs_ || habit.after_ms < 0) habit.answer.clear();
            if (deaf || hangs_) habit.done = false;
            if (habit.done && (command == "AT+BYPASS=0" || habit.leaves)) left = move(true);
            if (habit.done && command == "AT+BYPASS=1") move(false);
            if (habit.done && command.starts_with("AT+FREQ=")) hz_ = std::stoll(command.substr(8));
            if (habit.pulled_out) habit.answer.clear();
            events_.push_back({Clock::now(), deaf ? "(deaf) " + command : command, habit.answer, out_});
        }
        if (left) leaves();
        if (habit.pulled_out) return false;
        for (int waited = 0; waited < habit.after_ms && !stop_; ++waited)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (habit.answer.empty()) return true;
        const std::string end = only_cr ? "\r" : "\r\n";
        const std::string words = (echoes ? command + end : "") + habit.answer + end;
        if (::write(master_, words.data(), words.size()) > 0) answered_ = Clock::now();
        return true;
    }

    const std::string tty_, dev_;
    std::string port_;
    std::atomic<int> master_ = -1;
    int other_end_ = -1;
    std::thread thread_;
    std::atomic<bool> stop_ = true;
    Clock::time_point answered_{};

    mutable std::mutex mutex_;
    std::vector<Habit> habits_;
    std::vector<Event> events_;
    std::vector<Relay> relay_;
    bool out_ = false, hangs_ = false, hiccup_ = false;
    int64_t hz_ = 0;
};
}  // namespace ox::radio
