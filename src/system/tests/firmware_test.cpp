// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   tools/base_update/test/sim.py: names no author. MAVProxyUser wrote it, says OpenX6X00's CREDITS.md

// The radio chip's firmware: finding it in Xiegu's file, and writing it to a bootloader of our own that also
// fails in every way we know of. Those are from OpenX6X00's tools/base_update/test/sim.py.
#include "../firmware.hpp"

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>
#include <zlib.h>

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>

#include "../files.hpp"
#include "../xgf.hpp"
#include "check.hpp"
#include "common/paths.hpp"
#include "fake_others.hpp"
#include "radio.hpp"

using namespace ox;
using namespace ox::system;
using std::chrono::milliseconds;

namespace {
constexpr milliseconds patience{300};

// ---- The bootloader

class Bootloader {
public:
    explicit Bootloader(std::string mode) : mode_(std::move(mode)) {
        char name[100];
        CHECK(openpty(&fd_, &other_, name, nullptr, nullptr) == 0);
        termios t{};
        tcgetattr(other_, &t);
        cfmakeraw(&t);
        tcsetattr(other_, TCSANOW, &t);
        stream = name;
        static int count = 0;
        chip = place("/chip" + std::to_string(++count));
        std::filesystem::create_directories(place("/"));
        listen_ = socket(AF_UNIX, SOCK_SEQPACKET, 0);
        sockaddr_un here{};
        here.sun_family = AF_UNIX;
        std::strncpy(here.sun_path, chip.c_str(), sizeof here.sun_path - 1);
        CHECK(bind(listen_, reinterpret_cast<sockaddr*>(&here), sizeof here) == 0 &&
              listen(listen_, 20) == 0);
        chip_thread_ = std::thread([this] { answer_chip(); });
        thread_ = std::thread([this] { run(); });
    }
    ~Bootloader() {
        stop_ = true;
        shutdown(listen_, SHUT_RDWR);
        thread_.join();
        chip_thread_.join();
        for (const int fd : {fd_, other_, listen_}) close(fd);
        std::filesystem::remove(chip);
    }
    ChipDevices devices() const { return {"unix:" + chip, stream}; }

    std::string stream, chip, image;
    std::atomic<int> commands{0}, sent{0};  // over I2C, and over the serial line
    std::string wrong;                      // anything sent that must never be

private:
    void answer_chip() {
        while (!stop_) {
            const int c = accept(listen_, nullptr, nullptr);
            if (c < 0) return;
            char message[100];
            const ssize_t n = recv(c, message, sizeof message, 0);
            if (std::string(message, size_t(std::max(n, ssize_t(0)))) != std::string("W\xff\xfe\x0a\x80", 5))
                wrong = "something else over I2C";
            ++commands;
            send(c, "A", 1, MSG_NOSIGNAL);
            close(c);
        }
    }
    bool get(char* to, size_t size, milliseconds limit = milliseconds(50)) {
        const auto until = std::chrono::steady_clock::now() + limit;
        for (size_t at = 0; at < size;) {
            pollfd p{fd_, POLLIN, 0};
            if (stop_ || std::chrono::steady_clock::now() > until) return false;
            if (poll(&p, 1, 5) <= 0) continue;
            const ssize_t n = read(fd_, to + at, size - at);
            if (n > 0) at += size_t(n), sent += int(n);
        }
        return true;
    }
    void say(const std::string& s) { CHECK(write(fd_, s.data(), s.size()) > 0); }

    void run() {
        char c = 0;
        // The old firmware goes on streaming until it has heard the command twice.
        const auto began = std::chrono::steady_clock::now();
        while (!stop_ && (commands < 2 || mode_ == "dead" ||
                          ((mode_ == "silent" || mode_ == "stream") &&
                           std::chrono::steady_clock::now() - began < 2 * patience + milliseconds(50)))) {
            if (mode_ != "silent" && mode_ != "dead") say(std::string(64, '\x55'));
            get(&c, 1, milliseconds(3));
        }
        while (!stop_) {
            if (!get(&c, 1)) continue;
            if (c == 'c') say("y");
            if (c == 'r' && mode_ != "noerase") {
                // Longer than one wait, so it is asked for twice.
                std::this_thread::sleep_for(patience + milliseconds(50));
                tcflush(fd_, TCIFLUSH);  // it hears nothing meanwhile
                tcflush(other_, TCOFLUSH);
                say("g");
            }
            if (c == 'p') {
                say("g");
                if (mode_ == "nostart") continue;
                std::this_thread::sleep_for(milliseconds(20));
                say("CC");
                return receive();
            }
        }
    }
    // After that not one byte may come.
    void say_no(const std::string& how) {
        say(how);
        char c = 0;
        if (get(&c, 1, patience)) wrong = "went on after a no";
    }
    void receive() {
        for (int number = 1; !stop_; ++number) {
            char start = 0;
            if (!get(&start, 1, milliseconds(3000))) return;
            if (start == '\x04') {
                if (mode_ != "eot") say("\x06");
                return;
            }
            char rest[1028];
            if (!get(rest, sizeof rest, milliseconds(3000))) return;
            if (mode_ == "nak" && number == 100) return say_no("\x15");
            if (mode_ == "can" && number == 50) return say_no("\x18");
            if (mode_ == "garbage" && number == 10) return say_no("X");
            const uLong sum = crc(rest + 2);
            if (start != '\x02' || rest[0] != char(number) || rest[1] != char(~number) ||
                rest[1026] != char(sum >> 8) || rest[1027] != char(sum)) {
                wrong = "a bad block";
                return say("\x15");
            }
            image.append(rest + 2, 1024);
            say("\x06");
        }
    }
    static unsigned crc(const char* data) {
        unsigned sum = 0;
        for (int i = 0; i < 1024 * 8; ++i) {
            const bool bit = (data[i / 8] >> (7 - i % 8)) & 1, top = sum >> 15 & 1;
            sum = (sum << 1) & 0xffff;
            if (bit != top) sum ^= 0x1021;
        }
        return sum;
    }

    const std::string mode_;
    int fd_ = -1, other_ = -1, listen_ = -1;
    std::atomic<bool> stop_{false};
    std::thread thread_, chip_thread_;
};

std::string some_bytes(size_t size, unsigned seed = 1) {
    std::string out;
    while (out.size() < size) out += char((seed = seed * 1103515245 + 12345) >> 16);
    return out;
}

void writing() {
    const std::string whole = some_bytes(512 * 1024 - 100), part = whole.substr(0, 120 * 1024 - 100);
    const struct {
        const char* mode;
        Written how;
        bool all_there;
    } cases[] = {
        {"ok", Written::yes, true},           {"silent", Written::yes, true},
        {"stream", Written::yes, true},       {"dead", Written::not_begun, false},
        {"noerase", Written::halfway, false}, {"nostart", Written::halfway, false},
        {"nak", Written::halfway, false},     {"can", Written::halfway, false},
        {"garbage", Written::halfway, false}, {"eot", Written::halfway, true},
    };
    for (const auto& c : cases) {
        Bootloader chip(c.mode);
        const std::string& image = std::string(c.mode) == "ok" ? whole : part;
        int last = 0;
        const Written how = write_firmware(
            chip.devices(), image,
            [&](int percent) {
                CHECK(percent > last);
                last = percent;
            },
            std::string(c.mode) == "dead" ? milliseconds(60) : patience);
        if (how != c.how) CHECK_EQ(std::string(c.mode), "as it should be");
        CHECK_EQ(chip.wrong, "");
        CHECK_EQ(chip.image == image + std::string(100, '\xff'), c.all_there);
        CHECK_EQ(last == 100, how == Written::yes);
    }

    // Somebody else still has the line: not one byte goes out.
    Bootloader chip("ok");
    const int fd = open(chip.stream.c_str(), O_RDWR | O_NOCTTY);
    CHECK(flock(fd, LOCK_EX) == 0);
    CHECK(write_firmware(chip.devices(), whole, [](int) {}, patience) == Written::not_begun);
    CHECK(chip.commands == 0 && chip.sent == 0);
    close(fd);
}

// ---- Xiegu's file

std::string tar_file(const std::string& name, const std::string& content) {
    std::string head(512, '\0');
    head.replace(0, name.size(), name);
    char size[12];
    std::snprintf(size, sizeof size, "%011zo", content.size());
    head.replace(124, 11, size);
    head.replace(257, 5, "ustar");
    std::string out = head + content;
    out.resize((out.size() + 511) / 512 * 512);
    return out;
}

std::string zip(const std::string& name, const std::string& content) {
    std::string out("PK\3\4\x14\0\x08\0\x08\0", 10);
    out += std::string(16, '\0');
    out += char(name.size());
    out += std::string("\0\4\0", 3) + name + "more";
    z_stream z{};
    deflateInit2(&z, 1, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    std::string packed(deflateBound(&z, content.size()), '\0');
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    z.avail_in = uInt(content.size());
    z.next_out = reinterpret_cast<Bytef*>(packed.data());
    z.avail_out = uInt(packed.size());
    deflate(&z, Z_FINISH);
    packed.resize(z.total_out);
    deflateEnd(&z);
    return out + packed + "PK\1\2 and so on";
}

const std::string firmware = some_bytes(20'000, 7);

std::string card(const std::string& with) {
    return some_bytes(200 * 512, 3) + tar_file("./usr/firmware/README", "x") +
           tar_file("./usr/firmware/old.xgf", some_bytes(20'000, 8)) +
           tar_file("./usr/firmware/new.xgf", with) + some_bytes(100'000, 4);
}

std::string find(const std::string& file, size_t piece) {
    XgfFinder finder(firmware.size(), sha256(firmware));
    for (size_t at = 0; at < file.size(); at += piece)
        if (!finder.take(file.data() + at, std::min(piece, file.size() - at))) break;
    return finder.found();
}

void finding() {
    CHECK_EQ(sha256("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string file = zip("sdcard.img", card(firmware));
    for (const size_t piece : {size_t(7), size_t(1000), size_t(16384), file.size()})
        CHECK(find(file, piece) == firmware);

    std::string other = firmware;
    other[5000] ^= 1;
    CHECK(find(zip("sdcard.img", card(other)), 1000).empty());
    CHECK(find(zip("sdcard.img", card("")), 1000).empty());
    CHECK(find("<html>Not found</html>" + std::string(1000, ' '), 100).empty());
    CHECK(find(file.substr(0, file.size() / 2), 1000).empty());
    std::string broken = file;
    broken.replace(broken.size() * 55 / 100, 100, std::string(100, 'x'));  // in the middle of new.xgf
    CHECK(find(broken, 1000).empty());
}

// ---- All of it

struct World {
    Loop loop;
    Bus theirs{loop}, ours{loop};
    FakeRadio radio;
    FakeServer xiegu;
    Kept kept;
    Screen screen{ours};
    Bootloader chip;
    std::vector<std::string> steps;
    bool plugged_in = true, room = true;
    Firmware updater;

    explicit World(const std::string& mode, const std::string& compatible = "xiegu,x6200")
        : radio(theirs, json::object()),
          chip((put("/proc/device-tree/compatible", compatible), mode)),
          updater(loop, kept, screen,
                  {chip.devices(), [this] { return plugged_in; },
                   [this](std::function<void(bool)> ready) { steps.push_back("room"), ready(room); },
                   [this] { steps.push_back("back"); }, [this] { steps.push_back("done"); }, patience},
                  [] {},
                  {"1.0.8", "new.xgf", sha256(firmware), firmware.size(), xiegu.address() + "/big.zip",
                   double(zip("sdcard.img", card(firmware)).size())}) {
        xiegu.set("/big.zip", {zip("sdcard.img", card(firmware))});
    }
    static void put(const std::string& path, const std::string& text) {
        std::filesystem::create_directories(std::filesystem::path(place(path)).parent_path());
        std::ofstream(place(path)) << text;
    }
    std::string install(bool write = false) {
        try {
            updater.install(write);
        } catch (const Refused& e) {
            return e.what();
        }
        CHECK(until(loop, [&] { return !updater.status()["result"].is_null(); }, Millis(8000)));
        return updater.status()["result"]["words"];
    }
};
constexpr const char* ready = "Ready to write it. You won't hear anything until it's done.";

void all_goes_well() {
    {
        World w("ok");
        w.updater.chip_says("1.0.7");
        w.plugged_in = false;
        CHECK_EQ(w.install(), "Plug the radio in first.");
        w.plugged_in = true;
        CHECK_EQ(w.install(), ready);
        CHECK(w.chip.commands == 0 && w.chip.sent == 0 && w.steps.empty());  // the file only
        CHECK(w.updater.status()["ready"] == true);
        CHECK_EQ(w.install(), ready);
        CHECK_EQ(w.xiegu.requests().size(), 1u);  // it was kept

        CHECK_EQ(w.install(true),
                 "Done. The radio switches off by itself in about 4 minutes. Then switch it on again.");
        CHECK(w.steps == (std::vector<std::string>{"room", "done"}));
        CHECK(w.chip.image.substr(0, firmware.size()) == firmware);
        CHECK_EQ(w.updater.status()["job"]["step"].get<std::string>(), "done");
        CHECK_EQ(w.install(true), "It's busy with that already.");
    }
    {
        World next("dead");
        next.updater.chip_says("1.0.8");
        CHECK(until(next.loop, [&] { return next.radio.told("The radio firmware is now 1.0.8."); }));
        CHECK_EQ(next.install(), "1.0.8 is the right one.");
        CHECK(!std::filesystem::exists(paths::data("firmware/new.xgf")));
    }
    World later("dead");
    later.updater.chip_says("1.0.8");
    wait(later.loop, Millis(50));
    CHECK(later.radio.tells.empty());
}

void it_goes_wrong() {
    World w("dead");
    w.updater.chip_says("1.0.7");
    w.install();
    w.room = false;
    CHECK_EQ(w.install(true), "Nothing was changed. Try again.");
    CHECK(w.steps == (std::vector<std::string>{"room", "back"}));
    CHECK(w.chip.commands == 0 && w.chip.sent == 0);
    w.room = true;
    CHECK_EQ(w.install(true), "Nothing was changed. Try again.");
    CHECK(w.updater.status()["unfinished"] == false);
}

void it_can_be_done_again() {
    {
        World w("garbage");
        w.updater.chip_says("1.0.7");
        w.install();
        CHECK_EQ(w.install(true),
                 "It didn't finish, so the radio can't hear anything yet. Press Write to do it again.");
        CHECK(w.updater.status()["unfinished"] == true);
        CHECK(w.steps == std::vector<std::string>{"room"});  // Radio doesn't get the chip back like this
    }
    {
        World w("dead");
        CHECK_EQ(w.install(true),
                 "The radio chip didn't answer. Leave the radio on and plugged in, and press Write again.");
        CHECK(w.updater.status()["unfinished"] == true);
        // Radio would start the chip again to make it answer.
        CHECK(w.steps == std::vector<std::string>{"room"});
    }
    // The next start. The chip says nothing at all now, and only its bootloader answers.
    World w("ok");
    CHECK(w.updater.status()["unfinished"] == true && w.updater.status()["ready"] == true);
    CHECK_EQ(w.install(true),
             "Done. The radio switches off by itself in about 4 minutes. Then switch it on again.");
    CHECK(w.updater.status()["unfinished"] == false);
}

void another_radio() {
    {
        World w("ok", "xiegu,x6100");
        CHECK_EQ(w.install(true), "This firmware is only for the X6200.");
        CHECK(w.chip.commands == 0 && w.chip.sent == 0);
    }
    // The card says X6200 in any radio. The chip knows better.
    World card("ok");
    card.updater.chip_says("1.1.9");
    CHECK_EQ(card.install(true), "This firmware is only for the X6200.");
    CHECK(card.chip.commands == 0 && card.chip.sent == 0);
}

void wrong_files() {
    World w("ok");
    w.updater.chip_says("1.0.7");
    std::string other = firmware;
    other.back() ^= 1;
    w.xiegu.set("/big.zip", {zip("sdcard.img", card(other))});
    CHECK_EQ(w.install(), "Xiegu's file isn't the one we tested, so nothing was changed.");
    w.xiegu.set("/big.zip", {zip("sdcard.img", card(firmware)), 100'000});
    CHECK_EQ(w.install(), "The download stopped. Press to go on.");
    w.xiegu.set("/big.zip", {"", std::string::npos, 500});
    CHECK_EQ(w.install(), "The download stopped. Press to go on.");
    // Its address is fixed in our code, so going on would never help.
    w.xiegu.set("/big.zip", {"", std::string::npos, 404});
    CHECK_EQ(w.install(), "Xiegu's website doesn't have this file any more. Look for an OX62 update.");
    // One that was changed on the card is not written, but fetched again.
    World::put("/data/ox62/firmware/new.xgf", other);
    w.xiegu.set("/big.zip", {zip("sdcard.img", card(firmware))});
    CHECK_EQ(w.install(true), ready);
    CHECK(w.steps.empty() && w.chip.commands == 0 && w.chip.sent == 0);
}
}  // namespace

int main() {
    for (const auto test :
         {finding, writing, all_goes_well, it_goes_wrong, it_can_be_done_again, another_radio, wrong_files}) {
        new_root();
        test();
    }
    return checks_failed();
}
