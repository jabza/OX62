#include "meter.hpp"

#include <algorithm>
#include <cmath>

namespace ox::radio {
using namespace std::chrono_literals;

double front_end_db(const FrontEnd& f) {
    double db = 0.6 * (100 - f.rf_gain);
    if (f.pre) db -= 16;
    // On battery the attenuator really is that much stronger.
    if (f.att) db += !f.on_battery ? 16 : f.hz < 2'750'000 ? 59 : f.hz < 5'000'000 ? 34 : 28;
    return db;
}

void Meter::moved() {
    sum_ = 0;
    count_ = 0;
    first_ = true;
    peak_ = -200;
}

std::optional<Meter::Reading> Meter::reading(const chip::Packet& p, double add_db, Time now) {
    constexpr double start_db = -22;  // OpenX6X00's value for every radio
    sum_ += p.dbm + add_db + start_db;
    if (++count_ < 3 && !first_) return {};
    first_ = false;
    const double dbm = sum_ / count_;
    sum_ = 0;
    count_ = 0;
    if (dbm >= peak_ || now >= peak_until_) {
        peak_ = dbm;
        peak_until_ = now + 1500ms;
    }
    return Reading{std::round(dbm * 10) / 10, std::round(peak_ * 10) / 10};
}

int chip_span(int zoom) {
    return zoom >= 8 ? 3 : zoom >= 4 ? 2 : zoom >= 2 ? 1 : 0;
}

Picture picture(const chip::Packet& p, double dial_hz, int zoom, double add_db) {
    constexpr int points = chip::spectrum_points;
    const int span = chip_span(zoom);
    const double point_hz = 384'000.0 / (1 << span) / points;
    const int larger = std::max(1, zoom / 8);
    const int first = points / 2 - points / 2 / larger;
    // Half as many hertz in each point has half the noise, so without this the colours would change with the
    // zoom.
    const double add = add_db + 3.0 * (span - 1) - 126;
    Picture r;
    r.span_hz = point_hz / larger * (points - 1);
    r.centre_hz = dial_hz + (first - points / 2) * point_hz + r.span_hz / 2;
    for (int i = 0; i < points; ++i) {
        const int at = first + i / larger, next = std::min(at + 1, points - 1);
        const double part = static_cast<double>(i % larger) / larger;
        const double a = p.spectrum[static_cast<size_t>(at)], b = p.spectrum[static_cast<size_t>(next)];
        r.db[static_cast<size_t>(i)] = static_cast<float>(a + (b - a) * part + add);
    }
    return r;
}
}  // namespace ox::radio
