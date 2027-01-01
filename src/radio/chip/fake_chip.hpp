#pragma once
// Only for the tests: a radio chip in this program, on a socket and a pseudo-terminal, that writes down
// everything it is told. It does as little as the tests need. The pretend radio in tests/pretend is the
// strict one.
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "calibration.hpp"
#include "stream.hpp"

namespace ox::chip {
// A factory's block with this radio's own numbers in all other places.
inline Block a_block() {
    static constexpr int khz[block_bands][2]{{1800, 2000},   {3500, 4000},   {7000, 7300},   {10100, 10150},
                                             {14000, 14350}, {18068, 18168}, {21000, 21450}, {24890, 24990},
                                             {28000, 29700}, {50000, 54000}, {54001, 54002}};
    Block b;
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<uint8_t>(i * 37 + 11);
    const auto put = [&b](size_t at, uint64_t v, size_t bytes) {
        for (size_t i = 0; i < bytes; ++i) b[at + i] = static_cast<uint8_t>(v >> (8 * i));
    };
    put(280, 0, 1);
    put(281, 3360, 2);
    put(283, 3820, 2);
    for (size_t i = 0; i < block_bands; ++i) {
        put(285 + i * 20, static_cast<uint64_t>(khz[i][0]) * 1000, 8);
        put(285 + i * 20 + 8, static_cast<uint64_t>(khz[i][1]) * 1000, 8);
        put(285 + i * 20 + 16, 1, 4);
    }
    return b;
}

class FakeChip {
public:
    using Clock = std::chrono::steady_clock;
    struct Event {
        Clock::time_point time;
        char kind;  // 'W' a write, 'R' a read, 'G' a pin, 'F' it forgot everything, 'S' it took its own block
                    // again
        int address;  // or the pin
        std::vector<uint8_t> data;
    };

    explicit FakeChip(const std::string& folder) : socket_(folder + "/chip"), link_(folder + "/stream") {
        std::filesystem::create_directories(folder);
        std::filesystem::remove(socket_);
        std::filesystem::remove(link_);
        server_ = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        sockaddr_un at{};
        at.sun_family = AF_UNIX;
        socket_.copy(at.sun_path, sizeof at.sun_path - 1);
        if (::bind(server_, reinterpret_cast<sockaddr*>(&at), sizeof at) != 0 || ::listen(server_, 8) != 0)
            std::abort();
        port_ = ::posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (::grantpt(port_) != 0 || ::unlockpt(port_) != 0) std::abort();
        // Held open here as well, or the port breaks each time the other side closes it.
        other_end_ = ::open(::ptsname(port_), O_RDWR | O_NOCTTY | O_CLOEXEC);
        termios raw{};
        ::tcgetattr(other_end_, &raw);
        ::cfmakeraw(&raw);
        ::tcsetattr(other_end_, TCSANOW, &raw);
        std::filesystem::create_symlink(::ptsname(port_), link_);
        thread_ = std::thread([this] { run(); });
    }
    ~FakeChip() {
        stop_ = true;
        thread_.join();
        for (const int fd : {server_, port_, other_end_}) ::close(fd);
    }

    std::string chip_path() const { return "unix:" + socket_; }
    std::string stream_path() const { return link_; }

    // ---- What a test wants from it
    std::atomic<bool> packets = true, answers = true, ready = true;
    std::atomic<bool> hangs = false;    // whoever asks it something waits, and gets no answer
    std::atomic<int> fail = 0;          // this many of the next writes fail
    std::atomic<int> spoil = 0;         // this many of the next readings of the block have one wrong bit
    std::atomic<int> spoil_writes = 0;  // and this many of the next writes of it leave one
    std::atomic<bool> keeps_block = true;
    std::atomic<bool> hand_mic = false;  // somebody holds its talk button
    std::atomic<int> talks_at = 0;       // and begins to while the block is read, this many readings from now
    std::atomic<bool> stuck = false;     // once it sends, it goes on whatever it is told
    std::atomic<bool> starts_sending = true, power_button = false, external = false;
    std::atomic<int> swr = 10, battery_volts = 81, battery_percent = 64;
    std::atomic<uint32_t> mic_key = 0, atu_network = 0;
    std::atomic<int> atu_ready = 1;
    std::atomic<int> battery_celsius = 25;
    std::atomic<bool> too_hot = false;
    std::atomic<bool> x6100 = false;

    // How often it took its own block again after a pause.
    std::atomic<int> forgot = 0;

    // As after switching off and on: everything is gone, and the factory's block is back.
    void forget() {
        std::lock_guard lock(mutex_);
        words_.fill(0);
        block_ = factory_;
        events_.push_back({Clock::now(), 'F', 0, {}});
    }

    // ---- What it was told
    uint32_t word(size_t n) const {
        std::lock_guard lock(mutex_);
        return words_[n];
    }
    BandTable table() const { return table_of(block()); }
    void spoil_now() {
        std::lock_guard lock(mutex_);
        block_[200] ^= 0x20;
    }
    // With another firmware, or in another radio.
    void replace_block(const Block& b) {
        std::lock_guard lock(mutex_);
        factory_ = block_ = b;
    }
    Block block() const {
        std::lock_guard lock(mutex_);
        return block_;
    }
    bool key_down() const { return !pin_[0]; }
    bool sending() const { return sending_; }
    int pin(int line) const { return pin_[line == 203 ? 0 : line == 204 ? 1 : 2]; }
    std::vector<Event> events() const {
        std::lock_guard lock(mutex_);
        return events_;
    }
    size_t count() const {
        std::lock_guard lock(mutex_);
        return events_.size();
    }
    // Without what it did by itself.
    size_t told() const {
        std::lock_guard lock(mutex_);
        return static_cast<size_t>(
            std::ranges::count_if(events_, [](const Event& e) { return e.kind != 'S' && e.kind != 'F'; }));
    }

    template <class Fn>
    static bool until(Fn fn, std::chrono::milliseconds limit = std::chrono::milliseconds(3000)) {
        const auto end = Clock::now() + limit;
        while (!fn()) {
            if (Clock::now() > end) return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return true;
    }

private:
    void run() {
        std::vector<pollfd> fds{{server_, POLLIN, 0}};
        auto next = Clock::now();
        while (!stop_) {
            const auto wait = std::chrono::ceil<std::chrono::milliseconds>(next - Clock::now()).count();
            ::poll(fds.data(), fds.size(), static_cast<int>(std::max<int64_t>(0, wait)));
            if (fds[0].revents & POLLIN) fds.push_back({::accept(server_, nullptr, nullptr), POLLIN, 0});
            for (size_t i = 1; i < fds.size(); ++i)
                if (fds[i].revents && !answer(fds[i].fd)) {
                    ::close(fds[i].fd);
                    fds.erase(fds.begin() + static_cast<long>(i--));
                }
            fall_silent();
            if (Clock::now() >= next) {
                next += std::chrono::milliseconds(20);
                packet();
            }
        }
        for (size_t i = 1; i < fds.size(); ++i) ::close(fds[i].fd);
    }

    // The worst that a pause may do: it takes nothing for its settings any more and loads its block again.
    // Only the Morse wire isn't its to let go of.
    void fall_silent() {
        std::lock_guard lock(mutex_);
        if (Clock::now() - heard_ < std::chrono::milliseconds(1200)) return;
        heard_ = Clock::now();
        ++forgot;
        block_ = factory_;
        words_[12] &= ~0x46000u;
        words_[15] &= 0xff;
        events_.push_back({heard_, 'S', 0, {}});
    }

    bool answer(int fd) {
        std::array<uint8_t, 1024> m;
        const ssize_t n = ::recv(fd, m.data(), m.size(), 0);
        if (n < 3) return false;
        std::vector<uint8_t> out{'A'};
        std::unique_lock lock(mutex_);
        const bool talked = hand_mic;
        if (m[0] == 'G') {
            events_.push_back({Clock::now(), 'G', m[1], {m[2]}});
            pin_[m[1] == 203 ? 0 : m[1] == 204 ? 1 : 2] = m[2];
            if (m[1] == 204 && m[2]) {  // held in its reset
                words_.fill(0);
                block_ = factory_;
                stuck = false;
            }
        } else if (hangs) {
            return true;
        } else {
            const int address = m[1] << 8 | m[2];
            const std::vector<uint8_t> data(m.begin() + 3, m.begin() + n);
            if (!answers || (address != 0x2000 && fail > 0 && fail-- > 0)) {
                out.assign(1, 'N');
            } else if (heard_ = Clock::now(); m[0] == 'W') {
                write(address, data);
            } else {
                const size_t count = data[0] | size_t{data[1]} << 8;
                const auto in = read(address, count);
                out.insert(out.end(), in.begin(), in.end());
            }
        }
        lock.unlock();
        if (hand_mic && !talked) {
            packet();
            std::this_thread::sleep_for(std::chrono::milliseconds(30));  // until it's read
        }
        return ::send(fd, out.data(), out.size(), MSG_NOSIGNAL) > 0;
    }

    void write(int address, const std::vector<uint8_t>& data) {
        events_.push_back({Clock::now(), 'W', address, data});
        if (address == 0xf000) {
            if (keeps_block) std::copy(data.begin(), data.end(), block_.begin());
            if (keeps_block && spoil_writes > 0 && spoil_writes-- > 0) block_[200] ^= 0x20;
            return;
        }
        for (size_t i = 0; i < data.size(); ++i) {
            const size_t at = static_cast<size_t>(address) + i;
            if (at / 4 >= words_.size()) return;
            words_[at / 4] = (words_[at / 4] & ~(0xffu << (at % 4 * 8))) | uint32_t{data[i]} << (at % 4 * 8);
        }
    }

    std::vector<uint8_t> read(int address, size_t count) {
        events_.push_back({Clock::now(), 'R', address, {}});
        std::vector<uint8_t> in(count);
        if (address == 0x2000) in[0] = ready;
        if (address == 0) {
            const std::string version = x6100 ? "V1.1.9" : "V1.0.8";
            std::copy(version.begin(), version.end(), in.begin() + 0x41);
        }
        if (address == 0x100) {
            block_[0] = static_cast<uint8_t>(block_[0] + 1);  // as the real one does
            std::copy(block_.begin(), block_.begin() + static_cast<long>(count), in.begin());
            if (spoil > 0 && spoil-- > 0) in[200] ^= 0x20;
            if (talks_at > 0 && --talks_at == 0) hand_mic = true;
        }
        return in;
    }

    void packet() {
        std::vector<uint8_t> p(packet_bytes);
        const auto put = [&p](size_t at, uint32_t v) {
            for (size_t i = 0; i < 4; ++i) p[at + i] = static_cast<uint8_t>(v >> (8 * i));
        };
        {
            std::lock_guard lock(mutex_);
            const bool tuner = (words_[12] & 0x2000) && !atu_ready;
            const bool keyed = (words_[12] & 0x44000) || !pin_[0] || hand_mic || tuner || (stuck && sending_);
            sending_ = keyed && starts_sending;
            put(0, 0xaa5555aa);
            std::fill(p.begin() + 4, p.begin() + 0x204, 6);  // -120 dBm
            put(0x204, uint32_t{sending_} << 1 | uint32_t{atu_ready != 0} << 2 | uint32_t{external} << 3 |
                           uint32_t{external} << 4 | uint32_t{too_hot} << 7 | uint32_t{power_button} << 11);
            p[0x208] = 110;
            p[0x209] = sending_ ? static_cast<uint8_t>(words_[15] >> 8) : 0;
            p[0x20a] = sending_ ? static_cast<uint8_t>(swr) : 0;
            p[0x20c] = external ? 138 : 0;
            p[0x20d] = static_cast<uint8_t>(battery_volts);
            p[0x20e] = static_cast<uint8_t>(battery_percent);
            p[0x20f] = static_cast<uint8_t>(battery_celsius);
            put(0x210, atu_network);
            put(0x220, mic_key);
        }
        put(0x224, checksum(p.data()));
        std::vector<uint8_t> wire;
        for (const uint8_t b : p) {
            if (b == 0xc0)
                wire.insert(wire.end(), {0xdb, 0xdc});
            else if (b == 0xdb)
                wire.insert(wire.end(), {0xdb, 0xdd});
            else
                wire.push_back(b);
        }
        wire.push_back(0xc0);
        // When nobody reads, the port is full and the packet is lost, as on the real one.
        if (packets && ::write(port_, wire.data(), wire.size()) < 0) ::tcflush(other_end_, TCIFLUSH);
    }

    const std::string socket_, link_;
    int server_ = -1, port_ = -1, other_end_ = -1;
    mutable std::mutex mutex_;
    std::array<uint32_t, 54> words_{};
    Block factory_ = a_block(), block_ = factory_;
    std::vector<Event> events_;
    Clock::time_point heard_ = Clock::now();
    std::atomic<int> pin_[3] = {1, 0, 0};
    std::atomic<bool> sending_ = false, stop_ = false;
    std::thread thread_;
};
}  // namespace ox::chip
