#include "listening.hpp"

#include <cmath>

#include "../online.hpp"
#include "beacons.hpp"

namespace ox::online::bands {
namespace {
int64_t hz_of(int band) {
    return beacon_bands[static_cast<size_t>(band)].hz;
}
}  // namespace

Listening::Listening(Online& online, int choice, std::function<void()> moved,
                     std::function<void(const std::string&)> ended)
    : online_(online),
      choice_(choice),
      band_(band_to_hear(choice, -1, online.clock().now())),
      moved_(std::move(moved)),
      borrow_(std::make_unique<Borrow>(
          online, Wanted{.why = "beacons", .hz = hz_of(band_), .mode = "cw"}, [] {}, std::move(ended))) {
    look();
}

Listening::~Listening() {
    online_.loop().cancel(timer_);
}

void Listening::choose(int band) {
    choice_ = band;
    look();
}

void Listening::follow(int beacon) {
    follow_ = beacon;
    look();
}

// At the beginning of every turn.
void Listening::look() {
    const double now = online_.clock().now();
    const int band = band_to_hear(choice_, follow_, now);
    if (band != band_) {
        band_ = band;
        moved_();
        borrow_->move(hz_of(band));
    }
    online_.loop().cancel(timer_);
    const double next = (std::floor(now / beacon_turn_s) + 1) * beacon_turn_s;
    timer_ = online_.loop().after(online_.clock().until(next), [this] {
        timer_ = 0;
        look();
    });
}
}  // namespace ox::online::bands
