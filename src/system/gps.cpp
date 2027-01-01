#include "gps.hpp"

#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>

#include "clock.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
constexpr Millis search_every{2500};
constexpr speed_t speeds[] = {B9600, B4800, B38400, B115200};
constexpr double silent_after = 6;  // seconds
constexpr double time_again_after = 300;
constexpr size_t times_wanted = 5;
constexpr int places_wanted = 5;  // in a row, before the grid square is changed

double steady() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}  // namespace

Gps::Gps(Loop& loop, Settings& settings, Events events)
    : loop_(loop), settings_(settings), events_(std::move(events)) {
    settings_.on("gps.on", [this](const std::string&, const json&) { search(); });
    loop_.every(search_every, [this] { search(); });
}

void Gps::search() {
    if (!settings_.get("gps.on", true)) return close();
    if (fd_ >= 0) {
        if (steady() - heard_at_ < silent_after) return;
        close();  // nothing we understand: another speed, or not a GPS at all
    }
    std::vector<std::string> found;
    std::error_code e;
    for (const auto& entry : std::filesystem::directory_iterator(place("/dev"), e)) {
        const std::string name = entry.path().filename();
        if ((name.starts_with("ttyACM") || name.starts_with("ttyUSB")) && !leave_alone(name))
            found.push_back(entry.path());
    }
    std::erase_if(tried_, [&](const auto& t) { return std::ranges::find(found, t.first) == found.end(); });
    // The one that was tried least often, so that one which isn't a GPS doesn't stand in the way of one that
    // is.
    std::ranges::sort(found, std::less(), [this](const auto& path) { return std::pair(tried_[path], path); });
    for (const auto& path : found)
        if (open(path)) break;
}

// SmartCW is a Morse keyer: what comes in there can go on the air.
bool Gps::leave_alone(const std::string& port) const {
    const std::string usb = place("/sys/class/tty/" + port + "/device/../");
    const std::string id = read_line(usb + "idVendor") + ":" + read_line(usb + "idProduct");
    if (id == "1209:ff42" || id == "1209:ff43") return true;
    return id == "0483:5740" && std::ranges::find(not_wr12_, port) == not_wr12_.end();
}

void Gps::not_wr12(const std::vector<std::string>& ports) {
    not_wr12_ = ports;
    if (fd_ >= 0 && leave_alone(std::filesystem::path(path_).filename())) close();
}

bool Gps::open(const std::string& path) {
    fd_ = ::open(path.c_str(), O_RDONLY | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd_ < 0) return false;
    // Linux raises these two when it opens a port, and on some radio cables they are the talk button.
    const int lines = TIOCM_DTR | TIOCM_RTS;
    ::ioctl(fd_, TIOCMBIC, &lines);
    const speed_t speed = speeds[size_t(tried_[path]++) % std::size(speeds)];
    termios t{};
    if (tcgetattr(fd_, &t) == 0) {
        cfmakeraw(&t);
        t.c_cflag |= CLOCAL | CREAD;
        cfsetspeed(&t, speed);
        tcsetattr(fd_, TCSANOW, &t);
        tcflush(fd_, TCIFLUSH);  // the time in it is old
    }
    path_ = path;
    heard_ = false;
    heard_at_ = steady();
    watch_ = loop_.watch(fd_, EPOLLIN, [this](uint32_t) { read(); });
    return true;
}

void Gps::close() {
    if (fd_ < 0) return;
    loop_.cancel(watch_);
    ::close(fd_);
    fd_ = -1;
    nmea_ = {};
    ahead_.clear();
    heard_ = false;
    events_.changed();
}

void Gps::read() {
    char buffer[1024];
    const ssize_t n = ::read(fd_, buffer, sizeof buffer);
    if (n < 0 && errno == EAGAIN) return;
    if (n <= 0) return close();  // unplugged
    if (!nmea_.take(std::string(buffer, size_t(n)))) return;
    if (!heard_) --tried_[path_];  // this speed again next time
    heard_ = true;
    heard_at_ = steady();
    if (const auto time = nmea_.new_time()) {
        on_time(*time);
        on_place();
    }
    if (json now = status(); now != told_) {
        told_ = std::move(now);
        events_.changed();
    }
}

void Gps::on_time(double gps) {
    // Each line comes some time after the moment it speaks of, never before. So the one that seems furthest
    // ahead was held up least.
    ahead_.push_back(gps - clock_now());
    if (ahead_.size() < times_wanted) return;
    const double ahead = std::ranges::max(ahead_);
    ahead_.clear();
    if (time_told_ > 0 && steady() - time_told_ < time_again_after) return;
    time_told_ = steady();
    events_.time(ahead);
}

void Gps::on_place() {
    if (!nmea_.fix().at || !settings_.get("gps.grid", false)) return;
    const std::string grid = grid_of(*nmea_.fix().at);
    same_grid_ = grid == last_grid_ ? same_grid_ + 1 : 1;
    last_grid_ = grid;
    if (same_grid_ == places_wanted && grid != settings_.get("me.grid", std::string()))
        settings_.set({{"me.grid", grid}});
}

json Gps::status() const {
    if (!settings_.get("gps.on", true)) return {{"state", "off"}};
    if (fd_ < 0 || !heard_) return {{"state", "none"}};
    const Fix& fix = nmea_.fix();
    if (!fix.at) return {{"state", "looking"}, {"satellites", fix.satellites}};
    // To about 100 m, which is all anyone needs to know.
    const auto rounded = [](double degrees) { return std::round(degrees * 1e3) / 1e3; };
    return {{"state", "found"},
            {"satellites", fix.satellites},
            {"grid", grid_of(*fix.at)},
            {"lat", rounded(fix.at->lat)},
            {"lon", rounded(fix.at->lon)}};
}
}  // namespace ox::system
