// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from x6200control (https://github.com/gdyuldin/x6200control) and from OpenX6X00
// (https://github.com/Guru-RF/OpenX6X00), both under the LGPL 2.1 or later. Section 3 of that licence allows
// the GPL instead, and here it's version 3. Changed for OX62 in December 2026.
//   x6200control: Copyright (c) 2022 Belousov Oleg aka R1CBU
//   x6200control: Copyright (c) 2022 Rui Oliveira aka CT7ALW

#include "wire.hpp"

#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <thread>
#include <vector>

#include "common/log.hpp"

namespace ox::chip {
namespace {
constexpr uint16_t i2c_address = 0x72;
constexpr uint16_t at_versions = 0x0000, at_block = 0x0100, at_ready = 0x2000, at_block_write = 0xf000,
                   at_command = 0xfffe;
constexpr int tries = 3;
constexpr uint32_t bit_power_off = 0x10000;
// Every bit of word 12 the service knows. The calibration bit is not one of them.
constexpr uint32_t known_switches = quiet_switches | 0x2000 | 0x4000 | 0x40000;

constexpr int line_key = 203, line_reset = 204, line_usb_serial = 138;
constexpr const char* pins_label = "1c20800.pinctrl";

bool is_pretend(const std::string& path) {
    return path.starts_with("unix:");
}

int connect_to(const std::string& path) {
    const int fd = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    sockaddr_un to{};
    to.sun_family = AF_UNIX;
    path.copy(to.sun_path, sizeof to.sun_path - 1, std::strlen("unix:"));
    const timeval limit{.tv_sec = 1, .tv_usec = 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    if (::connect(fd, reinterpret_cast<const sockaddr*>(&to), sizeof to) == 0) return fd;
    ::close(fd);
    return -1;
}

// One message out and its answer in. False when the pretend chip is gone or says no.
bool ask(int& fd, std::span<const uint8_t> message, std::span<uint8_t> answer) {
    std::vector<uint8_t> in(answer.size() + 1);
    if (::send(fd, message.data(), message.size(), MSG_NOSIGNAL) < 0 ||
        ::recv(fd, in.data(), in.size(), 0) != static_cast<ssize_t>(in.size())) {
        // A short answer is a "no" that keeps its connection. Nothing at all means it has gone.
        if (in[0] != 'N') {
            ::close(fd);
            fd = -1;
        }
        return false;
    }
    if (in[0] != 'A') return false;
    std::copy(in.begin() + 1, in.end(), answer.begin());
    return true;
}
}  // namespace

// ---- Wire

bool Wire::open() {
    if (fd_ < 0) fd_ = is_pretend(path_) ? connect_to(path_) : ::open(path_.c_str(), O_RDWR | O_CLOEXEC);
    return fd_ >= 0;
}

void Wire::close() {
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

bool Wire::transfer(uint16_t address, std::span<const uint8_t> out, std::span<uint8_t> in) {
    if (!put_through(address, out, in)) return false;
    forgot_ = forgot_ || silent();
    last_ = Clock::now();
    return true;
}

bool Wire::put_through(uint16_t address, std::span<const uint8_t> out, std::span<uint8_t> in) {
    std::vector<uint8_t> message{static_cast<uint8_t>(address >> 8), static_cast<uint8_t>(address)};
    message.insert(message.end(), out.begin(), out.end());
    if (is_pretend(path_)) {
        message.insert(message.begin(), in.empty() ? 'W' : 'R');
        if (!in.empty()) {
            message.push_back(static_cast<uint8_t>(in.size()));
            message.push_back(static_cast<uint8_t>(in.size() >> 8));
        }
        return ask(fd_, message, in);
    }
    std::array<i2c_msg, 2> parts{{
        {.addr = i2c_address,
         .flags = 0,
         .len = static_cast<uint16_t>(message.size()),
         .buf = message.data()},
        {.addr = i2c_address, .flags = I2C_M_RD, .len = static_cast<uint16_t>(in.size()), .buf = in.data()},
    }};
    i2c_rdwr_ioctl_data both{.msgs = parts.data(), .nmsgs = in.empty() ? 1u : 2u};
    return ::ioctl(fd_, I2C_RDWR, &both) >= 0;
}

bool Wire::write(uint16_t address, std::span<const uint8_t> data) {
    for (int i = 0; i < tries; ++i) {
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (open() && transfer(address, data, {})) return true;
        stumbled_ = true;
    }
    return false;
}

bool Wire::read(uint16_t address, std::span<uint8_t> data) {
    for (int i = 0; i < tries; ++i) {
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        if (open() && transfer(address, {}, data)) return true;
    }
    return false;
}

bool Wire::write_word(size_t number, uint32_t word) {
    if (number == word_switches) word &= known_switches;
    std::array<uint8_t, 4> bytes;
    for (size_t i = 0; i < 4; ++i) bytes[i] = static_cast<uint8_t>(word >> (8 * i));
    return number < std::tuple_size_v<Words> && write(static_cast<uint16_t>(number * 4), bytes);
}

bool Wire::write_words(const Words& words) {
    std::array<uint8_t, std::tuple_size_v<Words> * 4> bytes;
    for (size_t i = 0; i < bytes.size(); ++i) {
        const uint32_t w = i / 4 == word_switches ? words[i / 4] & known_switches : words[i / 4];
        bytes[i] = static_cast<uint8_t>(w >> (8 * (i % 4)));
    }
    return write(0, bytes);
}

bool Wire::write_block(const Block& block) {
    return write(at_block_write, block);
}

bool Wire::command(uint16_t number) {
    const std::array<uint8_t, 2> bytes{static_cast<uint8_t>(number), static_cast<uint8_t>(number >> 8)};
    return write(at_command, bytes);
}

bool Wire::switch_off() {
    const bool asked = command(0x8009);
    const std::array<uint8_t, 4> bytes{0, 0, bit_power_off >> 16, 0};
    return write(word_switches * 4, bytes) || asked;
}

bool Wire::ready() {
    std::array<uint8_t, 1> r{};
    return open() && transfer(at_ready, {}, r) && r[0] == 1;
}

std::optional<std::string> Wire::firmware() {
    std::array<uint8_t, 129> versions{};
    if (!read(at_versions, versions)) return {};
    const auto from = versions.begin() + 0x41, to = from + 32;
    std::string text(from, std::find(from, to, 0));
    std::erase_if(text, [](unsigned char c) { return c <= ' ' || c > '~'; });
    if (text.starts_with('V') || text.starts_with('v')) text.erase(0, 1);
    return text;
}

std::optional<Block> Wire::read_block() {
    Block b{};
    if (!read(at_block, b)) return {};
    return b;
}

// ---- Pins

Pins::~Pins() {
    key_up();
    close();
}

void Pins::close() {
    std::lock_guard lock(mutex_);
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
}

bool Pins::open() {
    if (fd_ >= 0) return true;
    if (is_pretend(path_)) {
        fd_ = connect_to(path_);
        return fd_ >= 0;
    }
    // By its label, because the order of the numbers isn't promised.
    for (int i = 0; i < 8 && fd_ < 0; ++i) {
        const std::string name = "/dev/gpiochip" + std::to_string(i);
        const int chip = ::open(name.c_str(), O_RDWR | O_CLOEXEC);
        if (chip < 0) continue;
        gpiochip_info info{};
        if (::ioctl(chip, GPIO_GET_CHIPINFO_IOCTL, &info) == 0 && std::string(info.label) == pins_label) {
            gpio_v2_line_request r{};
            r.offsets[0] = line_key;
            r.offsets[1] = line_reset;
            r.offsets[2] = line_usb_serial;
            r.num_lines = 3;
            std::strcpy(r.consumer, "ox62-radio");
            r.config.flags = GPIO_V2_LINE_FLAG_OUTPUT;
            r.config.num_attrs = 1;
            r.config.attrs[0].attr.id = GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES;
            r.config.attrs[0].attr.values = 0b001;  // key up, not in reset, serial line to the chip
            r.config.attrs[0].mask = 0b111;
            if (::ioctl(chip, GPIO_V2_GET_LINE_IOCTL, &r) == 0)
                fd_ = r.fd;
            else
                log_error("The radio chip's pins can't be used: " + std::string(std::strerror(errno)));
        }
        ::close(chip);
    }
    return fd_ >= 0;
}

bool Pins::set(int line, bool value) {
    if (!open()) return false;
    if (is_pretend(path_)) {
        const std::array<uint8_t, 3> message{'G', static_cast<uint8_t>(line), value};
        return ask(fd_, message, {});
    }
    const uint64_t bit = line == line_key ? 1 : line == line_reset ? 2 : 4;
    gpio_v2_line_values v{.bits = value ? bit : 0, .mask = bit};
    return ::ioctl(fd_, GPIO_V2_LINE_SET_VALUES_IOCTL, &v) == 0;
}

// For the guard, which may only use system calls and does it once.
KeyGuard::LetGo Pins::let_go() const {
    if (is_pretend(path_))
        return [](int fd) {
            const uint8_t message[]{'G', line_key, 1};
            uint8_t answer[2];
            if (::send(fd, message, sizeof message, MSG_NOSIGNAL) > 0)
                (void)!::recv(fd, answer, sizeof answer, 0);
        };
    return [](int fd) {
        gpio_v2_line_values up{.bits = 1, .mask = 1};
        (void)::ioctl(fd, GPIO_V2_LINE_SET_VALUES_IOCTL, &up);
    };
}

bool Pins::key_down(const Press& press) {
    std::lock_guard lock(mutex_);
    if (!press.morse() || !open()) return false;
    if (!guard_ || !guard_->down(fd_)) {
        watch_the_key();  // something killed it
        if (!guard_->down(fd_)) return false;
    }
    return set(line_key, false);
}

void Pins::still_down() {
    std::lock_guard lock(mutex_);
    if (guard_ && fd_ >= 0) guard_->down(fd_);
}

bool Pins::key_up() {
    std::lock_guard lock(mutex_);
    const bool up = set(line_key, true) || set(line_key, true);  // the one that may never be missed
    if (up && guard_) guard_->up();
    return up;
}

bool Pins::hold_in_reset(bool held) {
    std::lock_guard lock(mutex_);
    const bool up = set(line_key, true);
    if (up && guard_) guard_->up();
    return up && set(line_reset, held);
}

bool Pins::usb_serial(bool to_linux) {
    std::lock_guard lock(mutex_);
    return set(line_usb_serial, to_linux);
}
}  // namespace ox::chip
