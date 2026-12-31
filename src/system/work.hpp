#pragma once
#include <functional>
#include <string>
#include <thread>

#include "common/bus.hpp"

namespace ox::system {
// One thing at a time that is too slow for the loop, like writing to a USB stick, in a thread of its own.
class Work {
public:
    explicit Work(Loop& loop) : loop_(loop) {}
    ~Work() {
        if (thread_.joinable()) thread_.join();
    }
    bool busy() const { return thread_.joinable(); }
    // done gets what slow returned, on the loop. A Refused in it becomes its sentence.
    void run(std::function<json()> slow, std::function<void(const Answer&)> done) {
        thread_ = std::thread([this, slow = std::move(slow), done = std::move(done)] {
            Answer a;
            try {
                a.value = slow();
                a.ok = true;
            } catch (const std::exception& e) {
                a.error = e.what();
            }
            loop_.post([this, a, done] {
                thread_.join();
                done(a);
            });
        });
    }

private:
    Loop& loop_;
    std::thread thread_;
};
}  // namespace ox::system
