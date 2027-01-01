#pragma once
// A GPS receiver in the USB socket: finds it, reads it, and says where and when we are.
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "nmea.hpp"

namespace ox::system {
class Gps {
public:
    struct Events {
        std::function<void()> changed;
        std::function<void(double ahead_s)> time;  // how far the GPS is ahead of our clock
    };
    Gps(Loop& loop, Settings& settings, Events events);
    ~Gps() { close(); }

    json status() const;
    // A WR12 has the same USB id as many receivers, and only Radio may say anything to that one. These are
    // the ports with that id where a person said that it's something else.
    void not_wr12(const std::vector<std::string>& ports);

private:
    bool leave_alone(const std::string& port) const;
    void search();
    bool open(const std::string& path);
    void close();
    void read();
    void on_time(double gps);
    void on_place();

    Loop& loop_;
    Settings& settings_;
    Events events_;
    Nmea nmea_;
    std::string path_;
    std::string last_grid_;
    std::map<std::string, int> tried_;  // how many speeds each device was tried at
    std::vector<std::string> not_wr12_;
    std::vector<double> ahead_;
    int fd_ = -1, same_grid_ = 0;
    bool heard_ = false;  // it really is a GPS
    double heard_at_ = 0, time_told_ = 0;
    Loop::Id watch_ = 0;
    json told_;
};
}  // namespace ox::system
