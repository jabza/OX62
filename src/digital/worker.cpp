#include "worker.hpp"

#include <sys/resource.h>
#include <unistd.h>

namespace ox::digital {
namespace {
constexpr int nice = 10;
}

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
