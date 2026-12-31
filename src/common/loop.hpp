#pragma once
// The one thread a service does its work on. Anything slow runs on a thread of its own and hands its result
// back with post().
#include <systemd/sd-event.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace ox {
using Millis = std::chrono::milliseconds;

class Loop {
public:
    Loop();
    ~Loop();
    Loop(const Loop&) = delete;
    Loop& operator=(const Loop&) = delete;

    using Id = uint64_t;  // 0 is never used, so it can mean "none"
    Id every(Millis period, std::function<void()> fn);
    Id after(Millis delay, std::function<void()> fn);
    Id watch(int fd, uint32_t epoll_events, std::function<void(uint32_t)> fn);
    void cancel(Id id);

    // The only member another thread may call.
    void post(std::function<void()> fn);

    // Runs until stop(), SIGTERM or SIGINT. Tells systemd that the service is alive while it runs.
    int run();
    void stop();
    sd_event* raw() { return event_; }

private:
    struct Source;
    static int on_time(sd_event_source*, uint64_t, void*) noexcept;
    static int on_io(sd_event_source*, int, uint32_t, void*) noexcept;
    Id timer(Millis delay, bool repeat, std::function<void()> fn);
    void take_posts();

    sd_event* event_ = nullptr;
    std::map<Id, std::unique_ptr<Source>> sources_;
    Id next_ = 1;
    int wake_ = -1;
    std::mutex mutex_;
    std::vector<std::function<void()>> posts_;
};
}  // namespace ox
