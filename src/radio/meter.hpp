#pragma once
// The signal meter and the picture of the band, in dBm at the antenna. The chip measures after its own
// preamplifier, attenuator and RF gain, so what those do is taken out again here.
#include <array>
#include <chrono>
#include <optional>
#include <vector>

#include "chip/stream.hpp"

namespace ox::radio {
struct FrontEnd {
    bool pre = false, att = false, on_battery = false;
    int rf_gain = 100;
    int64_t hz = 14'200'000;  // as the chip is tuned
};
// What to add to a level from the chip. Measured by OpenX6X00 on one radio.
double front_end_db(const FrontEnd& f);

class Meter {
public:
    using Time = std::chrono::steady_clock::time_point;
    struct Reading {
        double dbm, peak_dbm;
    };
    // For each packet while receiving. Answers every third one with the average, so about 10 a second. After
    // it moved the very first one is answered too, as whoever looks at 760 channels waits for that each time.
    std::optional<Reading> reading(const chip::Packet& p, double add_db, Time now);
    void moved();  // forgets what came from another frequency

private:
    double sum_ = 0;
    int count_ = 0;
    bool first_ = true;
    double peak_ = -200;
    Time peak_until_{};
};

struct Picture {
    double centre_hz, span_hz;  // of the first point to the last
    std::array<float, chip::spectrum_points> db;
};
// zoom is 1 to 32: 384 kHz divided by it. The chip does 1 to 8, and beyond that this enlarges the middle.
Picture picture(const chip::Packet& p, double dial_hz, int zoom, double add_db);
int chip_span(int zoom);  // 0 to 3
}  // namespace ox::radio
