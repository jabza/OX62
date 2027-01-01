#pragma once
// JS8's four speeds. A message goes out in frames of 79 tones, one in each turn.
#include <array>
#include <string>

namespace ox::digital {
struct Js8Speed {
    const char* name;  // as a kind of the mode
    int turn_s;
    double starts_s;
    int tone_samples;    // how long one tone lasts
    int number;          // JS8Call's own for this speed
    int bit;             // JS8Core's for reading it
    float reads_low_db;  // its strengths are so much too low, and everybody's are

    double spacing_hz() const { return 12000.0 / tone_samples; }
    double length_s() const { return 79 * tone_samples / 12000.0; }
    float width_hz() const { return static_cast<float>(8 * spacing_hz()); }
};

// The figures are JS8Call's.
constexpr std::array<Js8Speed, 4> js8_speeds = {{{"normal", 15, 0.5, 1920, 0, 1, 7.5f},
                                                 {"fast", 10, 0.2, 1200, 1, 2, 11},
                                                 {"turbo", 6, 0.1, 600, 2, 4, 16},
                                                 {"slow", 30, 0.5, 3840, 4, 8, 6}}};

inline const Js8Speed& js8_speed(const std::string& name) {
    for (const Js8Speed& s : js8_speeds)
        if (name == s.name) return s;
    return js8_speeds[0];
}
}  // namespace ox::digital
