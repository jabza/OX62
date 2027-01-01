#pragma once
// Sound for the tests, made by ourselves: noise, a weaker and a shifted copy of a signal, and things that
// nobody means well with.
#include <cmath>
#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <vector>

#include "digital/reader.hpp"

namespace ox::digital {
using Samples = std::vector<float>;

inline Samples silence(double s) {
    return Samples(static_cast<size_t>(s * rate));
}

inline void append(Samples& to, const Samples& more) {
    to.insert(to.end(), more.begin(), more.end());
}

// Noise all over the band, as loud as asked for.
inline Samples noise(double s, float loud, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::normal_distribution<float> normal(0, loud);
    Samples out = silence(s);
    for (float& x : out) x = normal(random);
    return out;
}

// So much noise on top that the signal is snr_db above it in 2,500 Hz. The signal is a steady one.
inline Samples in_noise(Samples s, double snr_db, unsigned seed = 1) {
    double power = 0;
    for (const float x : s) power += x * x;
    power /= static_cast<double>(s.size());
    const double all = power / std::pow(10, snr_db / 10) * (rate / 2.0) / 2500;
    const Samples n =
        noise(static_cast<double>(s.size() + 1) / rate, static_cast<float>(std::sqrt(all)), seed);
    for (size_t i = 0; i < s.size(); ++i) s[i] += n[i];
    return s;
}

inline Samples tone(double s, double hz, float loud = 0.5f) {
    Samples out = silence(s);
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = loud * static_cast<float>(std::sin(2 * M_PI * hz * static_cast<double>(i) / rate));
    return out;
}

// Something like speech: a buzz whose pitch and three resonances wander, in syllables with gaps.
inline Samples babble(double s, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<double> any(0, 1);
    Samples out = silence(s);
    double phase = 0;
    for (size_t from = 0; from < out.size();) {
        const auto length = static_cast<size_t>((0.08 + 0.25 * any(random)) * rate);
        const bool gap = any(random) < 0.25;
        const double pitch = 90 + 120 * any(random), slide = 40 * (any(random) - 0.5);
        const double tops[] = {300 + 500 * any(random), 900 + 1300 * any(random), 2200 + 700 * any(random)};
        for (size_t i = 0; i < length && from + i < out.size(); ++i) {
            const double at = static_cast<double>(i) / static_cast<double>(length);
            const double now = pitch + slide * at;
            phase += 2 * M_PI * now / rate;
            if (gap) continue;
            double x = 0;
            for (int k = 1; k * now < 3000; ++k) {
                double loud = 0;
                for (const double top : tops) loud += 1 / (1 + std::pow((k * now - top) / 90, 2));
                x += loud * std::sin(k * phase);
            }
            out[from + i] = static_cast<float>(0.15 * x * std::sin(M_PI * at));
        }
        from += length;
    }
    return out;
}

// What a broken driver or somebody with bad intentions might bring.
inline std::vector<std::pair<std::string, Samples>> nasty(double s) {
    std::vector<std::pair<std::string, Samples>> out;
    out.emplace_back("silence", silence(s));
    Samples x = silence(s);
    for (size_t i = 0; i < x.size(); ++i) x[i] = i / 7 % 2 ? 1.0f : -1.0f;
    out.emplace_back("a loud square wave", x);
    for (float& v : x) v = 1;
    out.emplace_back("nothing but one", x);
    x = noise(s, 0.3f, 7);
    for (size_t i = 0; i < x.size(); i += 97) x[i] = i % 2 ? NAN : i % 3 ? INFINITY : 1e38f;
    out.emplace_back("not numbers", x);
    x = silence(s);
    for (size_t i = 0; i < x.size(); i += 1200) x[i] = 1;
    out.emplace_back("clicks", x);
    x = silence(s);
    double phase = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        phase += 2 * M_PI * (100 + 5800 * std::fmod(static_cast<double>(i) / rate, 1.0)) / rate;
        x[i] = static_cast<float>(std::sin(phase));
    }
    out.emplace_back("a sweep", x);
    return out;
}

// In pieces as they really come, 20 ms and a bit more or less.
template <class Fn>
void in_pieces(const Samples& s, double time, Fn fn) {
    size_t at = 0;
    for (size_t n = 200; at < s.size(); n = n == 280 ? 200 : n + 20) {
        n = std::min(n, s.size() - at);
        fn(time + static_cast<double>(at) / rate, std::span(s).subspan(at, n));
        at += n;
    }
}
}  // namespace ox::digital
