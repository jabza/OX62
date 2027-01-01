// SPDX-License-Identifier: GPL-3.0-only
// This is from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later. Section 3 of
// that licence allows the GPL instead, and here it's version 3. Changed for OX62 in January 2027: only for
// one's own key, and by the time of each edge in place of steps of 8 ms.
//   src/cw_decoder/element_timer.cpp, after Georgy Dyuldin's receiver in x6100_gui

#pragma once
// Dots, dashes and rests from when a key went down and up. It learns how fast that person keys.
#include <array>
#include <vector>

namespace ox::morse {
enum class Sign { dot, dash, letter_ends, word_ends };

class KeyTiming {
public:
    static constexpr double slowest_wpm = 5, fastest_wpm = 60;

    // About how fast it will be. Taken at once when it's far from what was learnt.
    void expect(double wpm);
    // at_ms only ever grows. Each adds what has become clear.
    void edge(bool down, double at_ms, std::vector<Sign>& signs);
    void time_is(double now_ms, std::vector<Sign>& signs);
    void forget_key();  // the key is up, and whatever it was doing doesn't count

    double wpm() const { return 1200 / dot_ms_; }
    bool heard_speed() const { return heard_speed_; }  // and not only expected

private:
    static constexpr int slots = 300;  // of 4 ms
    void mark_ends(double ms, std::vector<Sign>& signs);
    void rest_ends(double ms, std::vector<Sign>& signs);
    void learn(double ms);
    double dot_seen(double least) const;
    void set_dot(double ms);
    void set_borders();
    void start_over(double dot_ms);

    std::array<double, slots> lengths_{};  // how often each was seen. Old ones fade
    int seen_ = 0;
    std::array<double, 16> rests_{};  // the last ones between letters
    int rests_seen_ = 0;

    double dot_ms_ = 1200.0 / 18;
    double new_dot_ = 0;  // another speed, until it's seen often enough
    int new_seen_ = 0;
    bool heard_speed_ = false;
    double dash_from_ = 2 * dot_ms_, letter_from_ = 1.7 * dot_ms_, word_from_ = 5 * dot_ms_;

    bool down_ = false;
    double since_ms_ = 0;
    bool in_letter_ = false, in_word_ = false;  // something was sent, and its end wasn't told yet
};
}  // namespace ox::morse
