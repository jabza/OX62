#pragma once
// The sleep timer: switches the radio off after a while, unless somebody is still there.
#include <functional>

#include "common/settings.hpp"
#include "screen.hpp"

namespace ox::system {
class SleepTimer {
public:
    // minute: how long a minute is, which the tests make shorter.
    SleepTimer(Loop& loop, Settings& settings, Screen& screen, std::function<bool()> sending,
               std::function<void()> changed, std::function<void()> off, Millis minute = Millis(60'000));
    json status() const;  // {off_at, last_minute}
    void stay_on();       // a button was pressed

private:
    void set(int minutes);
    void last_minute();
    void end();

    Loop& loop_;
    Settings& settings_;
    Screen& screen_;
    std::function<bool()> sending_;
    std::function<void()> changed_, off_;
    const Millis minute_;
    Loop::Id timer_ = 0;
    double off_at_ = 0;
    bool last_ = false;
};
}  // namespace ox::system
