#pragma once
// systemd, BlueZ, RAUC and GitHub, as far as System uses them.
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "fake.hpp"

namespace ox::system {
struct FakeSystemd {
    explicit FakeSystemd(Bus& bus);
    // "start bluetooth.service" and so on, in order.
    std::vector<std::string> log;
    std::function<bool(const std::string& entry)> works = [](const std::string&) { return true; };
    bool takes_jobs = true;
    Fake fake;

private:
    int job_ = 0;
};

struct FakeBlueZ {
    struct Device {
        std::string address, name, icon;
        bool answers = true;
        std::string asks = "";  // "pin" or "passkey": BlueZ then wants a code from our agent, or shows one
    };
    FakeBlueZ(Bus& bus, std::vector<Device> devices);
    void add_adapter(const std::string& name);
    std::string path(const std::string& address) const;
    json at(const std::string& address, const std::string& property) const;

    std::vector<Device> devices;
    std::vector<std::string> log;
    std::string agent, code;  // what our agent answered
    Fake fake;

private:
    void pair(const Device& device);
};

struct FakeRauc {
    explicit FakeRauc(Bus& bus);
    // What happens after InstallBundle: percents, then this result.
    int result = 0;
    std::string error, refuses;
    bool busy = false, silent = false;
    std::string primary = "system.0";  // what the startup code starts next
    std::vector<std::string> log;
    Fake fake;
};

// Answers on localhost, one request after the other.
class FakeServer {
public:
    FakeServer();
    ~FakeServer();
    std::string address() const { return "http://127.0.0.1:" + std::to_string(port_); }

    struct Page {
        std::string text;
        size_t stop_after = std::string::npos;  // hang up after so many bytes
        int status = 200;
    };
    void set(const std::string& path, Page page);
    std::vector<std::string> requests();  // each with its headers

private:
    void run();
    void serve(int fd);
    int listen_ = -1, port_ = 0;
    std::atomic<bool> stop_{false};
    std::mutex mutex_;
    std::map<std::string, Page> pages_;
    std::vector<std::string> requests_;
    std::thread thread_;
};
}  // namespace ox::system
