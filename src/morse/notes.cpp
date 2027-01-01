#include "notes.hpp"

#include <algorithm>
#include <cmath>

#include "common/morse.hpp"

namespace ox::morse {
namespace {
constexpr double edge_s = 0.005;  // a sudden one clicks
// The chip's own tone goes by steps of 0.77 dB, 63 of them (src/cw_own_tone.h in OpenX6X00), and ours with
// it. How loud the two are side by side is a guess until it was heard on a radio.
constexpr double loudest = 0.5, step_db = 0.77;
constexpr int steps = 63;

double level(int volume) {
    const int chip = std::clamp(volume, 0, 100) * steps / 100;
    return chip ? loudest * std::pow(10, step_db * (chip - steps) / 20) : 0;
}
}  // namespace

std::vector<float> notes(const std::string& text, double wpm, double tone_hz, int tone_volume, int rate) {
    std::vector<float> sound(static_cast<size_t>(notes_begin_s * rate));
    const double loud = level(tone_volume), turn = 2 * M_PI * tone_hz / rate;
    const auto samples = [&](std::chrono::microseconds t) {
        return static_cast<size_t>(std::chrono::duration<double>(t).count() * rate);
    };
    for (const MorseStep& s : morse_steps(text, wpm)) {
        const size_t down = samples(s.down), from = sound.size();
        sound.resize(from + down + samples(s.up));
        for (size_t i = 0; i < down; ++i) {
            const double near = static_cast<double>(std::min(i, down - i)) / rate / edge_s;
            const double shape = near >= 1 ? 1 : 0.5 - 0.5 * std::cos(M_PI * near);
            sound[from + i] = static_cast<float>(loud * shape * std::sin(turn * static_cast<double>(i)));
        }
    }
    return sound;
}
}  // namespace ox::morse
