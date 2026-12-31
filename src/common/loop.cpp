#include "loop.hpp"

#include <signal.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <stdexcept>
#include <system_error>

namespace ox {
static int must(int r, const char* what) {
    if (r < 0) throw std::system_error(-r, std::generic_category(), what);
    return r;
}

struct Loop::Source {
    Loop* loop;
    Id id;
    sd_event_source* source = nullptr;
    uint64_t period_us = 0;  // 0: runs once
    std::function<void()> on_time;
    std::function<void(uint32_t)> on_io;
    ~Source() { sd_event_source_disable_unref(source); }
};

Loop::Loop() {
    must(sd_event_new(&event_), "sd_event_new");
    sigset_t stop_signals;
    sigemptyset(&stop_signals);
    sigaddset(&stop_signals, SIGTERM);
    sigaddset(&stop_signals, SIGINT);
    // Threads started later inherit this, so the signals always arrive here.
    pthread_sigmask(SIG_BLOCK, &stop_signals, nullptr);
    must(sd_event_add_signal(event_, nullptr, SIGTERM, nullptr, nullptr), "SIGTERM");
    must(sd_event_add_signal(event_, nullptr, SIGINT, nullptr, nullptr), "SIGINT");
    must(sd_event_set_watchdog(event_, 1), "watchdog");
    wake_ = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (wake_ < 0) throw std::system_error(errno, std::generic_category(), "eventfd");
    watch(wake_, EPOLLIN, [this](uint32_t) { take_posts(); });
}

Loop::~Loop() {
    sources_.clear();
    close(wake_);
    sd_event_unref(event_);
}

// noexcept: an error nobody handled ends the service, and systemd starts it again with a clean state.
int Loop::on_time(sd_event_source*, uint64_t, void* data) noexcept {
    auto* s = static_cast<Source*>(data);
    Loop* loop = s->loop;
    const Id id = s->id;
    // A copy, because the function may cancel its own timer.
    const auto fn = s->on_time;
    if (s->period_us) {
        uint64_t now = 0;
        sd_event_now(loop->event_, CLOCK_MONOTONIC, &now);
        // From now and not from when it was due: after a pause a timer runs once, not once for every turn it
        // missed.
        sd_event_source_set_time(s->source, now + s->period_us);
        sd_event_source_set_enabled(s->source, SD_EVENT_ONESHOT);
        fn();
    } else {
        loop->cancel(id);
        fn();
    }
    return 0;
}

int Loop::on_io(sd_event_source*, int, uint32_t events, void* data) noexcept {
    const auto fn = static_cast<Source*>(data)->on_io;
    fn(events);
    return 0;
}

Loop::Id Loop::timer(Millis delay, bool repeat, std::function<void()> fn) {
    auto s = std::make_unique<Source>();
    s->loop = this;
    s->id = next_++;
    s->on_time = std::move(fn);
    const auto us = static_cast<uint64_t>(delay.count()) * 1000;
    s->period_us = repeat ? std::max<uint64_t>(us, 1) : 0;
    must(sd_event_add_time_relative(event_, &s->source, CLOCK_MONOTONIC, us, 1000, on_time, s.get()),
         "timer");
    const Id id = s->id;
    sources_[id] = std::move(s);
    return id;
}

Loop::Id Loop::every(Millis period, std::function<void()> fn) {
    return timer(period, true, std::move(fn));
}
Loop::Id Loop::after(Millis delay, std::function<void()> fn) {
    return timer(delay, false, std::move(fn));
}

Loop::Id Loop::watch(int fd, uint32_t epoll_events, std::function<void(uint32_t)> fn) {
    auto s = std::make_unique<Source>();
    s->loop = this;
    s->id = next_++;
    s->on_io = std::move(fn);
    must(sd_event_add_io(event_, &s->source, fd, epoll_events, on_io, s.get()), "watch");
    const Id id = s->id;
    sources_[id] = std::move(s);
    return id;
}

void Loop::cancel(Id id) {
    sources_.erase(id);
}

void Loop::post(std::function<void()> fn) {
    {
        std::lock_guard lock(mutex_);
        posts_.push_back(std::move(fn));
    }
    const uint64_t one = 1;
    [[maybe_unused]] auto n = write(wake_, &one, sizeof one);
}

void Loop::take_posts() {
    uint64_t count;
    [[maybe_unused]] auto n = read(wake_, &count, sizeof count);
    std::vector<std::function<void()>> posts;
    {
        std::lock_guard lock(mutex_);
        posts.swap(posts_);
    }
    for (auto& fn : posts) fn();
}

int Loop::run() {
    return must(sd_event_loop(event_), "sd_event_loop");
}
void Loop::stop() {
    sd_event_exit(event_, 0);
}
}  // namespace ox
