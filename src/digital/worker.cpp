#include "worker.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include <utility>

#include "common/log.hpp"

namespace ox::digital {
namespace {
constexpr int nice = 10;
constexpr size_t most_sound = 3000;  // pieces of 20 ms
}  // namespace

Worker::Worker(Loop& loop) : loop_(loop), thread_([this] { run(); }) {}

Worker::~Worker() {
    {
        std::lock_guard lock(mutex_);
        ending_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

void Worker::work(std::function<void()> job) {
    {
        std::lock_guard lock(mutex_);
        jobs_.push_back(std::move(job));
    }
    wake_.notify_one();
}

void Worker::hear(std::function<void()> job, const std::function<void()>& anew) {
    const size_t behind = waiting();
    if (behind >= most_sound && !std::exchange(too_busy_, true))
        log_warning("The radio is too busy, so some of what came in isn't read");
    if (too_busy_ && behind) return;
    if (std::exchange(too_busy_, false)) anew();
    work(std::move(job));
}

void Worker::tell(std::function<void()> fn) {
    loop_.post([fn = std::move(fn), alive = std::weak_ptr(alive_)] {
        if (alive.lock()) fn();
    });
}

size_t Worker::waiting() const {
    std::lock_guard lock(mutex_);
    return jobs_.size();
}

void Worker::run() {
    setpriority(PRIO_PROCESS, static_cast<id_t>(gettid()), nice);
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return ending_ || !jobs_.empty(); });
            if (ending_) return;
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        job();
    }
}
}  // namespace ox::digital
