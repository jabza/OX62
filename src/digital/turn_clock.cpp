#include "turn_clock.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ox::digital {
namespace {
constexpr double day_s = 86400;
constexpr double first_year = 1767225600;  // 2026-01-01: before this, nobody has set the clock
constexpr size_t enough = 5;
constexpr double remembers_s = 300;
constexpr float place_hz = 20;
}  // namespace

double Clock::now() const {
    using namespace std::chrono;
    return now_ ? now_() : duration<double>(system_clock::now().time_since_epoch()).count();
}

// Both clocks have to be read at the same moment, and Linux may put us aside in between.
double Clock::apart() const {
    using namespace std::chrono;
    for (int tries = 0;; ++tries) {
        const auto before = steady_clock::now();
        const double utc = now();
        const auto after = steady_clock::now();
        if (after - before < milliseconds(1) || tries == 10)
            return utc - duration<double>(after.time_since_epoch()).count();
    }
}

double Clock::at(Moment then) const {
    return apart() + std::chrono::duration<double>(then.time_since_epoch()).count();
}

Clock::Moment Clock::moment(double utc) const {
    return Moment(std::chrono::duration_cast<Moment::duration>(std::chrono::duration<double>(utc - apart())));
}

bool Clock::is_set() const {
    return now() >= first_year;
}

bool Turn::even() const {
    return std::fmod(std::round(std::fmod(begins, day_s) / s), 2) == 0;
}

Turn turn_at(double time, double turn_s) {
    return {std::floor(time / turn_s) * turn_s, turn_s};
}

Turns::Turns(Loop& loop, const Clock& clock, std::function<void(const Turn&)> began)
    : loop_(loop), clock_(clock), began_(std::move(began)) {}

void Turns::follow(double turn_s) {
    if (turn_s == turn_s_) return;
    turn_s_ = turn_s;
    last_ = turn_s ? turn_at(clock_.now(), turn_s).begins : 0;
    loop_.cancel(timer_);
    timer_ = 0;
    if (turn_s) wait();
}

std::optional<Turn> Turns::now() const {
    if (!turn_s_) return {};
    return turn_at(clock_.now(), turn_s_);
}

void Turns::wait() {
    // Never longer than a quarter of a second, as somebody may set the clock meanwhile.
    const double left = turn_at(clock_.now(), turn_s_).ends() - clock_.now();
    timer_ = loop_.after(Millis(std::clamp(static_cast<int>(std::ceil(left * 1000)), 1, 250)), [this] {
        timer_ = 0;
        wait();
        const Turn turn = turn_at(clock_.now(), turn_s_);
        if (turn.begins == last_) return;
        last_ = turn.begins;
        began_(turn);
    });
}

void ClockOff::heard(double time, float mark_hz, float late_s) {
    late_[static_cast<int>(mark_hz / place_hz)] = {time, late_s};
}

std::optional<double> ClockOff::s(double now) const {
    std::vector<float> all;
    for (const auto& [place, l] : late_)
        if (std::abs(now - l.time) < remembers_s) all.push_back(l.s);
    if (all.size() < enough) return {};
    const auto middle = all.begin() + static_cast<ptrdiff_t>(all.size() / 2);
    std::nth_element(all.begin(), middle, all.end());
    return *middle;
}
}  // namespace ox::digital
