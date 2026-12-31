// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   tools/base_update/base_flash.c: names no author. MAVProxyUser wrote it, says OpenX6X00's CREDITS.md

#include "bootloader.hpp"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <optional>

#include "common/log.hpp"

namespace ox::system {
namespace {
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr uint16_t chip_on_bus = 0x72;
constexpr uint8_t start = 0x02, end = 0x04, taken = 0x06;
constexpr size_t block = 1024;

// ---- The two ways to the chip

class Serial {
public:
    Serial(const std::string& path, milliseconds patience)
        : patience_(patience), fd_(open(path.c_str(), O_RDWR | O_NOCTTY | O_CLOEXEC)) {
        termios t{};
        // The lock shows that Radio really has let go of it.
        if (fd_ < 0 || flock(fd_, LOCK_EX | LOCK_NB) || tcgetattr(fd_, &t)) return;
        cfmakeraw(&t);
        cfsetspeed(&t, B1152000);
        t.c_cflag |= CLOCAL | CREAD;
        t.c_cflag &= ~tcflag_t(CRTSCTS);
        t.c_cc[VMIN] = 0;
        ready_ = tcsetattr(fd_, TCSANOW, &t) == 0;
        tcflush(fd_, TCIOFLUSH);
    }
    ~Serial() {
        if (fd_ >= 0) close(fd_);
    }
    Serial(const Serial&) = delete;
    Serial& operator=(const Serial&) = delete;

    bool ready() const { return ready_; }
    void put(const uint8_t* data, size_t size) {
        while (size) {
            const ssize_t n = write(fd_, data, size);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return;  // no answer will come, which ends it
            data += n, size -= size_t(n);
        }
    }
    void put(char c) { put(reinterpret_cast<const uint8_t*>(&c), 1); }
    std::optional<uint8_t> get(milliseconds limit) {
        pollfd p{fd_, POLLIN, 0};
        uint8_t c = 0;
        if (poll(&p, 1, int(limit.count())) <= 0 || read(fd_, &c, 1) != 1) return {};
        return c;
    }
    // Reads until this one comes.
    bool wait_for(uint8_t wanted, milliseconds limit) {
        const auto until = Clock::now() + limit;
        while (Clock::now() < until)
            if (get(milliseconds(10)) == wanted) return true;
        return false;
    }
    // Sends c until it is answered with that.
    bool ask(char c, uint8_t answer, int times) {
        for (int i = 0; i < times; ++i) {
            put(c);
            if (wait_for(answer, patience_)) return true;
        }
        return false;
    }
    milliseconds patience() const { return patience_; }

private:
    milliseconds patience_;
    int fd_;
    bool ready_ = false;
};

// "Go into your bootloader", in the chip's own words. The only command here, as the others have no place in
// this.
void ask_for_bootloader(const std::string& chip) {
    uint8_t command[] = {0xff, 0xfe, 0x0a, 0x80};
    if (!chip.starts_with("unix:")) {
        const int fd = open(chip.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0) return;
        i2c_msg message{chip_on_bus, 0, sizeof command, command};
        i2c_rdwr_ioctl_data all{&message, 1};
        // It fails when the chip is in its bootloader already, which is as well.
        (void)ioctl(fd, I2C_RDWR, &all);
        close(fd);
        return;
    }
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    sockaddr_un to{};
    to.sun_family = AF_UNIX;
    std::strncpy(to.sun_path, chip.c_str() + 5, sizeof to.sun_path - 1);
    char message[5] = {'W'};
    std::memcpy(message + 1, command, sizeof command);
    if (connect(fd, reinterpret_cast<sockaddr*>(&to), sizeof to) == 0 &&
        send(fd, message, sizeof message, MSG_NOSIGNAL) > 0) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 100) > 0) (void)!recv(fd, message, sizeof message, 0);
    }
    close(fd);
}

// ---- The steps

uint16_t checksum(const uint8_t* data) {
    unsigned sum = 0;
    for (size_t i = 0; i < block; ++i) {
        sum ^= unsigned(data[i]) << 8;
        for (int bit = 0; bit < 8; ++bit) sum = sum & 0x8000 ? (sum << 1) ^ 0x1021 : sum << 1;
    }
    return uint16_t(sum);
}

// The firmware stops, and the bootloader answers with Y now and then. If it doesn't come to that, the next
// step finds out for certain: Xiegu's app goes on as well.
void into_bootloader(const ChipDevices& devices, Serial& serial) {
    int answers = 0;
    const auto until = Clock::now() + 2 * serial.patience();
    while (answers <= 10 && Clock::now() < until) {
        serial.put('c');
        ask_for_bootloader(devices.chip);
        const auto next = Clock::now() + milliseconds(100);
        while (answers <= 10 && Clock::now() < next)
            if (const auto c = serial.get(milliseconds(10)); c == 'y' || c == 'Y') ++answers;
    }
}

// XMODEM: whoever receives says C when it's ready, and goes on saying it until the first block comes.
bool ready_for_file(Serial& serial) {
    return serial.ask('p', 'g', 3) && serial.wait_for('C', 2 * serial.patience());
}

bool send_block(Serial& serial, uint8_t number, const std::string& firmware, size_t at) {
    uint8_t packet[block + 5];
    packet[0] = start, packet[1] = number, packet[2] = uint8_t(~number);
    std::memset(packet + 3, 0xff, block);
    std::memcpy(packet + 3, firmware.data() + at, std::min(block, firmware.size() - at));
    const uint16_t sum = checksum(packet + 3);
    packet[block + 3] = uint8_t(sum >> 8), packet[block + 4] = uint8_t(sum);
    serial.put(packet, sizeof packet);
    // No second try: the bootloader has none either.
    std::optional<uint8_t> answer;
    do answer = serial.get(2 * serial.patience());
    while (answer == 'C' && number == 1);
    return answer == taken;
}
}  // namespace

Written write_firmware(const ChipDevices& devices, const std::string& firmware,
                       const std::function<void(int)>& percent, milliseconds patience) {
    Serial serial(devices.stream, patience);
    if (!serial.ready()) {
        log_error("Radio firmware: the serial line isn't free");
        return Written::not_begun;
    }
    into_bootloader(devices, serial);
    if (!serial.ask('c', 'y', 10)) {
        log_error("Radio firmware: the bootloader doesn't answer");
        return Written::not_begun;
    }
    percent(5);
    // From here on the old firmware is gone. It takes longer than one wait, so this is asked twice, which is
    // normal.
    if (!serial.ask('r', 'g', 3)) {
        log_error("Radio firmware: the chip couldn't be wiped");
        return Written::halfway;
    }
    percent(10);
    if (!ready_for_file(serial)) {
        log_error("Radio firmware: the chip doesn't want the file");
        return Written::halfway;
    }
    int told = 10;
    for (size_t at = 0; at < firmware.size(); at += block) {
        if (!send_block(serial, uint8_t(at / block + 1), firmware, at)) {
            log_error("Radio firmware: the chip didn't take block " + std::to_string(at / block + 1));
            return Written::halfway;
        }
        const int now = 10 + int(90 * at / firmware.size());
        if (now != told) percent(told = now);
    }
    serial.put(char(end));
    if (serial.get(2 * patience) != taken) {
        log_error("Radio firmware: the chip didn't say that it has everything");
        return Written::halfway;
    }
    percent(100);
    return Written::yes;
}
}  // namespace ox::system
