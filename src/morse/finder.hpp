#pragma once
// Where in the receiver's sound somebody keys Morse, if anybody does. It also triggers on other signals that
// come and go: Guard says which are Morse.
#include <array>
#include <span>
#include <vector>

namespace ox::morse {
constexpr int rate = 4000;  // of all sound in this folder

// The strength of every tone from 300 to 1200 Hz, 25 times a second, of the last 6 seconds.
class Tones {
public:
    static constexpr int size = 320, hop = 160;  // 80 ms of sound, every 40 ms
    static constexpr float step_hz = static_cast<float>(rate) / size;
    static constexpr int first = 24, count = 73;
    static constexpr int keeps = 150;

    Tones();
    // Takes sound up to the end of the next row, and answers how much that was.
    size_t hear(std::span<const float> sound, bool& new_row);
    void forget();
    int rows() const { return rows_; }
    // The power of tone t, the oldest row is 0.
    float at(int row, int t) const;
    static float hz(float t) { return (t + first) * step_hz; }

private:
    void add_row();
    std::array<float, size> window_, cos_, sin_, sound_;
    int filled_ = 0, next_ = 0, rows_ = 0;
    std::vector<float> power_;
};

// Who keys, for somebody who measures the same sound himself.
struct Keyed {
    float hz = 0;     // their tone, 0 when nobody does
    float noise = 0;  // what Tones has where there is only noise
};

class Finder {
public:
    void hear(std::span<const float> sound);
    void forget();
    // The tone a station has that is tuned in right. Whoever keys within 60 Hz of it is the one that is
    // meant.
    void tone(float hz) { wanted_ = hz; }

    bool keyed() const { return keyed_; }  // somebody does, in the last seconds
    float hz() const { return hz_; }       // their tone, or the last one's; 0 before the first
    Keyed who() const { return keyed_ ? Keyed{hz_, noise_} : Keyed{}; }
    float over_db() const { return over_; }  // how far the keyed tone stands over the noise

private:
    struct Noise {
        float level = 0;
        std::vector<int> tones;  // that the receiver lets through
    };
    struct Score {
        float loud, keyed;  // dB
    };
    void look();
    Noise listen_between();
    void even_out(const std::vector<int>& inside);
    void take(int t);  // one tone, all its moments
    Score score(int t, float noise);
    Tones tones_;
    std::vector<float> column_, even_;
    float wanted_ = 0, hz_ = 0, over_ = 0, noise_ = 0;
    bool keyed_ = false;
    int since_look_ = 0;
};
}  // namespace ox::morse
