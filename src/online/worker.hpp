#pragma once
// A thread for what takes long: a site that answers slowly, or the forecast.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include "common/loop.hpp"

namespace ox::online {
class Worker {
public:
    explicit Worker(Loop& loop);
    // Drops what hasn't begun, and waits for the job that runs. So a job looks at ending() several times a
    // second.
    ~Worker();
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    // The jobs run one after the other. Called on the loop.
    void work(std::function<void()> job);
    // From a job: runs this on the loop, unless the worker is gone by then.
    void tell(std::function<void()> fn);
    const std::atomic<bool>& ending() const { return ending_; }

private:
    void run();

    Loop& loop_;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    std::atomic<bool> ending_ = false;
    std::thread thread_;
};
}  // namespace ox::online
