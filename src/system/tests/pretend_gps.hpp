#pragma once
// A GPS receiver on a serial port that the test plugs in and speaks for.
#include <fcntl.h>
#include <pty.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

#include "../clock.hpp"
#include "../files.hpp"
#include "check.hpp"

namespace ox::system {
// With its checksum.
inline std::string sentence(const std::string& inside) {
    unsigned sum = 0;
    for (const char c : inside) sum ^= static_cast<unsigned char>(c);
    char end[8];
    std::snprintf(end, sizeof end, "*%02X\r\n", sum);
    return "$" + inside + end;
}

struct PretendGps {
    explicit PretendGps(const std::string& name) : path(place("/dev/" + name)) {
        std::filesystem::create_directories(place("/dev"));
        char slave[100];
        CHECK(openpty(&fd, &other, slave, nullptr, nullptr) == 0);
        fcntl(fd, F_SETFL, O_NONBLOCK);
        std::filesystem::create_symlink(slave, path);
    }
    ~PretendGps() { unplug(); }
    void unplug() {
        if (fd < 0) return;
        std::error_code e;
        std::filesystem::remove(path, e);
        close(fd);
        close(other);
        fd = -1;
    }
    // Whether anyone listens or not.
    void say(const std::string& text) { (void)!write(fd, text.data(), text.size()); }
    // What Linux knows of its USB side.
    void has_id(const std::string& vendor, const std::string& product) const {
        const std::string usb =
            place("/sys/class/tty/" + std::filesystem::path(path).filename().string() + "/");
        std::filesystem::create_directories(usb + "device");
        std::ofstream(usb + "idVendor") << vendor << "\n";
        std::ofstream(usb + "idProduct") << product << "\n";
    }
    std::string path;
    int fd = -1, other = -1;
};

inline std::string rmc_now(double ahead, const char* place = "5128.6780,N,00000.0880,W") {
    const double t = clock_now() + ahead;
    const time_t whole = time_t(t);
    tm u{};
    gmtime_r(&whole, &u);
    char text[160];
    std::snprintf(text, sizeof text, "GPRMC,%02d%02d%05.2f,A,%s,0.0,,%02d%02d%02d,,,A", u.tm_hour, u.tm_min,
                  u.tm_sec + std::floor((t - double(whole)) * 100) / 100, place, u.tm_mday, u.tm_mon + 1,
                  u.tm_year % 100);
    return sentence(text);
}
}  // namespace ox::system
