#pragma once
// Sound for the tests: what our own senders make, moved to another place in the band, with noise, fading and
// crackles. It's the same every time.
#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "digital/text/fourier.hpp"
#include "digital/text/text_modes.hpp"

namespace ox::digital::text {
using Samples = std::vector<float>;

inline const TextMode& mode_called(const std::string& name) {
    const auto& all = text_modes();
    return *std::find_if(all.begin(), all.end(), [&](const TextMode& m) { return m.name == name; });
}

// The signal without its carrier, turning at 0 Hz.
inline std::vector<Complex> at_zero(const Samples& sound) {
    constexpr int half = 100;
    std::vector<float> low_pass;
    for (int i = -half; i <= half; ++i) {
        const double t = 2 * M_PI * 800 / rate * i;
        low_pass.push_back(static_cast<float>((i ? std::sin(t) / (M_PI * i) : 1600. / rate) *
                                              (0.5 + 0.5 * std::cos(M_PI * i / half))));
    }
    std::vector<Complex> mixed(sound.size() + 2 * half), out(sound.size());
    for (size_t i = 0; i < sound.size(); ++i)
        mixed[i + half] =
            2 * sound[i] * turned(-static_cast<double>(sent_mark_hz) / rate * static_cast<double>(i));
    for (size_t i = 0; i < out.size(); ++i)
        for (size_t k = 0; k < low_pass.size(); ++k) out[i] += low_pass[k] * mixed[i + k];
    return out;
}
inline Samples at(const std::vector<Complex>& signal, float hz) {
    Samples out(signal.size());
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = (signal[i] * turned(static_cast<double>(hz) / rate * static_cast<double>(i))).real();
    return out;
}

// What a signal becomes on its way over two paths, each of which comes and goes by itself.
inline std::vector<Complex> faded(const std::vector<Complex>& signal, double spread_hz, double late_s,
                                  unsigned seed) {
    std::minstd_rand random(seed);
    std::normal_distribution<double> normal;
    struct Wave {
        double hz, begins;
    };
    const auto path = [&] {
        std::vector<Wave> waves;
        for (int i = 0; i < 24; ++i) waves.push_back({spread_hz / 2 * normal(random), normal(random)});
        std::vector<Complex> gains;
        for (size_t i = 0; i < signal.size() / 120 + 2; ++i) {
            Complex g = 0;
            for (const Wave& w : waves) g += turned(w.begins + w.hz * static_cast<double>(i) / 100);
            gains.push_back(g / std::sqrt(48.f));
        }
        return gains;
    };
    const auto first = path(), second = path();
    const auto late = static_cast<size_t>(late_s * rate);
    std::vector<Complex> out(signal.size());
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = signal[i] * first[i / 120];
        if (i >= late) out[i] += signal[i - late] * second[i / 120];
    }
    return out;
}

inline float rms(const Samples& s) {
    double sum = 0;
    for (const float x : s) sum += x * x;
    return static_cast<float>(std::sqrt(sum / static_cast<double>(s.size())));
}

class Band {
public:
    explicit Band(double seconds, unsigned seed = 1)
        : sound(static_cast<size_t>(seconds * rate)), random_(seed) {}

    void add(double from_s, const Samples& signal, float level = 1) {
        const auto from = static_cast<size_t>(from_s * rate);
        for (size_t i = 0; i < signal.size() && from + i < sound.size(); ++i)
            sound[from + i] += level * signal[i];
    }
    // Above signals of this level (rms), so many dB in 2500 Hz.
    void noise(float level, double snr_db) {
        std::normal_distribution<float> normal(
            0, static_cast<float>(level * std::sqrt(rate / 2 / 2500.) * std::pow(10, -snr_db / 20)));
        for (float& s : sound) s += normal(random_);
    }
    // Static from far away storms: a few hard crackles a second.
    void crackles(float level) {
        std::exponential_distribution<double> pause(3);
        std::normal_distribution<float> normal(0, level);
        for (double t = pause(random_); t < seconds(); t += pause(random_)) {
            const auto from = static_cast<size_t>(t * rate);
            for (size_t i = 0; i < rate / 50 && from + i < sound.size(); ++i)
                sound[from + i] += normal(random_) * std::exp(-static_cast<float>(i) / 60);
        }
    }
    void carrier(float hz, float level) {
        for (size_t i = 0; i < sound.size(); ++i)
            sound[i] += level * turned(static_cast<double>(hz) / rate * static_cast<double>(i)).real();
    }
    // Dots, dashes and pauses in any order, 24 words a minute.
    void morse(float hz, float level) {
        const size_t dot = rate / 20;
        float key = 0;
        size_t i = 0;
        const auto send = [&](size_t dots, float to) {
            for (const size_t end = i + dots * dot; i < end && i < sound.size(); ++i) {
                key += (to - key) * .02F;
                sound[i] +=
                    level * key * turned(static_cast<double>(hz) / rate * static_cast<double>(i)).real();
            }
        };
        while (i < sound.size()) {
            const auto next = random_() % 3;
            if (next < 2) send(next == 0 ? 1 : 3, 1);
            send(next < 2 ? 1 : 2, 0);
        }
    }
    double seconds() const { return static_cast<double>(sound.size()) / rate; }

    Samples sound;

private:
    std::minstd_rand random_;
};

// How many letters of 100 were read, less those that weren't sent. Lines don't count.
inline double read_right(const std::string& sent, std::string read) {
    std::erase_if(read, [](char c) { return c < ' '; });
    std::vector<size_t> row(read.size() + 1);
    for (size_t i = 0; i <= read.size(); ++i) row[i] = i;
    for (size_t s = 1; s <= sent.size(); ++s) {
        size_t corner = std::exchange(row[0], s);
        for (size_t r = 1; r <= read.size(); ++r) {
            const size_t change = corner + (sent[s - 1] != read[r - 1]);
            corner = row[r];
            row[r] = std::min({change, row[r] + 1, row[r - 1] + 1});
        }
    }
    return 100 * (1 - static_cast<double>(row.back()) / static_cast<double>(sent.size()));
}

// What is shown of a sound when the mark is at this place from the beginning.
inline std::string read(const std::string& mode, const std::string& kind, const Samples& sound, float hz) {
    const TextKind k = mode_called(mode).reads(kind);
    std::string text;
    Squelch squelch(k.squelch);
    const auto decoder = k.decoder(hz, [&](const Letter& l) {
        if (!l.text) return;
        for (const Letter& shown : squelch.put(l)) text += shown.text;
    });
    constexpr size_t piece = 240;
    for (size_t i = 0; i < sound.size(); i += piece)
        decoder->feed(std::span(sound).subspan(i, std::min(piece, sound.size() - i)));
    return text;
}

// The signals there are at its end.
inline std::vector<float> signals(const std::string& mode, const std::string& kind, const Samples& sound) {
    const auto finder = mode_called(mode).reads(kind).signals();
    for (size_t i = 0; i + 240 <= sound.size(); i += 240) finder->feed(std::span(sound).subspan(i, 240));
    return finder->now();
}

}  // namespace ox::digital::text
