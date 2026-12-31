#include "beacon.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <utility>

namespace ox::digital {
namespace {
constexpr double before_s = 10;  // to make the sound in
}

std::string beacon_text(const std::string& call, const std::string& grid, double watts, bool second) {
    // The only powers that WSPR has, in dB over a thousandth of a watt.
    int dbm = 0;
    const double exactly = 10 * std::log10(watts * 1000);
    for (int tens = 0; tens <= 60; tens += 10)
        for (const int d : {tens, tens + 3, tens + 7})
            if (std::abs(d - exactly) < std::abs(dbm - exactly)) dbm = d;
    const std::string power = " " + std::to_string(dbm);
    if (call.find('/') == std::string::npos) return call + " " + grid.substr(0, 4) + power;
    return second && grid.size() >= 6 ? "<" + call + "> " + grid.substr(0, 6) + power : call + power;
}

Beacon::Beacon(Loop& loop, const Clock& clock, std::function<void(const Turn&)> send)
    : loop_(loop), clock_(clock), send_(std::move(send)) {}

void Beacon::start(int every, const Turn& now) {
    every_ = every;
    if (!next_) next(now.after(1));
}

void Beacon::stop() {
    every_ = 0;
    next_.reset();
    loop_.cancel(std::exchange(timer_, 0));
}

void Beacon::sent() {
    if (!every_ || !next_) return;
    // From 2 on, so never two in a row, and as many on average as was asked for.
    const int gap = std::uniform_int_distribution(2, std::max(2, 2 * every_ - 2))(dice_);
    next(next_->after(gap));
}

void Beacon::cut() {
    if (!next_ || timer_) return;
    next_->begins > clock_.now() ? next(*next_) : sent();
}

// The clock may be set while it waits.
void Beacon::turn(const Turn& now) {
    if (next_ && (next_->begins < now.begins || next_->begins > now.after(2 * every_).begins))
        next(now.after(1));
}

std::optional<double> Beacon::next_time() const {
    if (!next_) return {};
    return next_->begins;
}

void Beacon::next(const Turn& turn) {
    if (!every_) return;
    next_ = turn;
    loop_.cancel(timer_);
    const double wait = std::max(0.0, turn.begins - before_s - clock_.now());
    timer_ = loop_.after(Millis(std::lround(wait * 1000)), [this] {
        timer_ = 0;
        send_(*next_);
    });
}
}  // namespace ox::digital
