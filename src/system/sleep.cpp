#include "sleep.hpp"

#include "clock.hpp"

namespace ox::system {
SleepTimer::SleepTimer(Loop& loop, Settings& settings, Screen& screen, std::function<bool()> sending,
                       std::function<void()> changed, std::function<void()> off, Millis minute)
    : loop_(loop),
      settings_(settings),
      screen_(screen),
      sending_(std::move(sending)),
      changed_(std::move(changed)),
      off_(std::move(off)),
      minute_(minute) {
    settings_.on("system.sleep_min",
                 [this](const std::string&, const json& v) { set(v.is_number() ? v.get<int>() : 0); });
}

void SleepTimer::set(int minutes) {
    loop_.cancel(timer_);
    timer_ = 0;
    last_ = false;
    off_at_ = minutes > 0 ? clock_now() + minutes * 60 : 0;
    if (minutes > 0) timer_ = loop_.after((minutes - 1) * minute_, [this] { last_minute(); });
    changed_();
}

void SleepTimer::last_minute() {
    last_ = true;
    timer_ = loop_.after(minute_, [this] { end(); });
    screen_.tell("Switching off in 1 minute. Press any button to stay on.", "warn");
    changed_();
}

void SleepTimer::end() {
    timer_ = 0;
    try {
        if (!sending_()) return off_();
    } catch (const Refused&) {
        // Not now: the radio chip's firmware is being written.
    }
    timer_ = loop_.after(minute_ / 60, [this] { end(); });
}

void SleepTimer::stay_on() {
    if (last_) settings_.set({{"system.sleep_min", 0}});
}

json SleepTimer::status() const {
    return {{"off_at", off_at_ > 0 ? json(int64_t(off_at_)) : json()}, {"last_minute", last_}};
}
}  // namespace ox::system
