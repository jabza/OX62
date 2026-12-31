#include "tones.hpp"

#include <algorithm>
#include <cmath>

namespace ox {
namespace {
// One tone that fades in and out, as a sudden edge would click.
void add(std::vector<float>& out, int rate, double hz, double seconds, double level) {
    constexpr double fade_s = 0.005;
    const auto n = static_cast<size_t>(seconds * rate);
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / rate, edge = std::min(t, seconds - t) / fade_s;
        const double shape = edge >= 1 ? 1 : 0.5 - 0.5 * std::cos(M_PI * std::max(0.0, edge));
        out.push_back(static_cast<float>(level * shape * std::sin(2 * M_PI * hz * t)));
    }
}
// Half of the loudest, because a beep is on top of whatever the volume knob is at. Ears hear in steps like
// this.
double level(double volume) {
    return 0.5 * volume * volume;
}
}  // namespace

std::vector<float> press_beep(int rate, double volume) {
    std::vector<float> s;
    add(s, rate, 1000, 0.04, level(volume));
    return s;
}

std::vector<float> start_up_sound(int rate, double volume) {
    std::vector<float> s;
    add(s, rate, 523, 0.12, level(volume));
    add(s, rate, 659, 0.12, level(volume));
    add(s, rate, 784, 0.25, level(volume));
    return s;
}
}  // namespace ox
