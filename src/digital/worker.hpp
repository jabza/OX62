#pragma once
// A thread for the slow work of a reader or a sender, below everything that shows, sounds and moves.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include "common/loop.hpp"

namespace ox::digital {
class Worker {
public:
    explicit Worker(Loop& loop);
    // Drops what hasn't begun, and waits for the job that runs. So a job is short, or looks at ending() at
    // least every 0.2 s.
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    // The jobs run one after the other. Called on the loop.
    void work(std::function<void()> job);
    // The same for a piece of sound. When a minute of it waits nothing more is taken until all of that is
    // done, and `anew` comes before the next piece: what goes over a hole would be half a picture of each
    // side.
    void hear(std::function<void()> job, const std::function<void()>& anew);
    // From a job: runs this on the loop, unless the worker is gone by then.
    void tell(std::function<void()> fn);

    size_t waiting() const;  // jobs that haven't begun
    bool ending() const { return ending_; }

private:
    void run();

    Loop& loop_;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    std::atomic<bool> ending_ = false;
    bool too_busy_ = false;  // the loop's
    std::thread thread_;
};
}  // namespace ox::digital
