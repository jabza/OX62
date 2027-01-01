#include "keyer.hpp"

#include <pthread.h>
#include <sched.h>

#include <algorithm>

#include "common/log.hpp"

namespace ox::chip {
namespace {
// Nothing else on the radio may hold up a dot. Above everything but the kernel's own work.
void go_first() {
    sched_param p{};
    p.sched_priority = 60;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &p) != 0)
        log_warning("The Morse key isn't allowed to go before other work, so dots may be uneven");
}
}  // namespace

Keyer::Keyer(Loop& loop, Link& link, Pins& pins) : loop_(loop), link_(link), pins_(pins) {
    pins_.watch_the_key();
}

void Keyer::press(const Press& press) {
    let_go();
    number_ = link_.press(press, Clock::now() + longest_silence);
}

void Keyer::morse(std::vector<MorseStep> steps, std::function<void(size_t)> fn) {
    press(morse_);
    steps_ = std::move(steps);
    on_step_ = std::move(fn);
}

void Keyer::hold() {
    const auto until = Clock::now() + longest_silence;
    link_.hold(until);
    std::lock_guard lock(mutex_);
    until_ = until;
}

void Keyer::let_go() {
    end_thread();
    link_.let_go();
    number_ = 0;
    failed_ = false;
    steps_.clear();
    on_step_ = nullptr;
}

void Keyer::end_thread() {
    if (!thread_.joinable()) return;
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

void Keyer::chip_says(const Link::Status& status) {
    if (!number_) return;
    if (status.failed == number_) failed_ = true;
    if (status.pressed != number_ && thread_.joinable()) {
        // The link let go of it, so the chip may not have our settings any more.
        end_thread();
        failed_ = true;
    }
    if (status.pressed != number_ || steps_.empty()) return;
    stop_ = false;
    until_ = Clock::now() + longest_silence;
    thread_ =
        std::thread([this, steps = std::exchange(steps_, {}), number = number_] { key(steps, number); });
}

bool Keyer::rest_until(Clock::time_point time, bool down) {
    std::unique_lock lock(mutex_);
    while (!stop_) {
        const auto now = Clock::now();
        if (now >= until_) return false;  // the service hangs
        if (now >= time) return true;
        if (down) pins_.still_down();
        wake_.wait_until(lock, std::min({time, until_, now + KeyGuard::news_every}));
    }
    return false;
}

void Keyer::key(std::vector<MorseStep> steps, uint64_t number) {
    go_first();
    const auto tell = [&](size_t step) {
        loop_.post([this, number, step] {
            if (number != number_) return;
            const auto fn = on_step_;  // a copy, because fn may let go, and that forgets on_step_
            if (step)
                fn(step);
            else
                failed_ = true;
        });
    };
    // Each edge has its time from the first one, so that lateness never adds up.
    auto time = Clock::now();
    for (size_t i = 0; i < steps.size(); ++i) {
        tell(i + 1);
        if (!pins_.key_down(morse_)) return tell(0);
        const bool go_on = rest_until(time += steps[i].down, true);
        pins_.key_up();
        if (!go_on || !rest_until(time += steps[i].up, false)) return;
    }
    tell(steps.size() + 1);
}
}  // namespace ox::chip
