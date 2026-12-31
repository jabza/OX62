#pragma once
// Time stations as the radio hears them with its dial below their carrier, made by ourselves from what they
// publish.
#include <cmath>
#include <cstdint>
#include <ctime>
#include <initializer_list>
#include <string>

#include "made_sound.hpp"

namespace ox::digital {
// WWV's 60 pulses for the minute that begins at this time.
inline std::string code_of(std::time_t utc) {
    std::tm t{};
    gmtime_r(&utc, &t);
    std::string s(60, '0');
    s[0] = '-';
    for (size_t i = 9; i < 60; i += 10) s[i] = 'P';
    const auto put = [&](int v, std::initializer_list<size_t> seconds) {
        for (const size_t at : seconds) s[at] = v & 1 ? '1' : '0', v >>= 1;
    };
    const int year = t.tm_year % 100, day = t.tm_yday + 1;
    put(year % 10, {4, 5, 6, 7});
    put(year / 10, {51, 52, 53, 54});
    put(t.tm_min % 10, {10, 11, 12, 13});
    put(t.tm_min / 10, {15, 16, 17});
    put(t.tm_hour % 10, {20, 21, 22, 23});
    put(t.tm_hour / 10, {25, 26});
    put(day % 10, {30, 31, 32, 33});
    put(day / 10 % 10, {35, 36, 37, 38});
    put(day / 100, {40, 41});
    put(1, {50});
    return s;
}

// The strength of each tone at this moment.
struct TimeTones {
    double carrier = 0;  // at the dial's distance
    double tone = 0;     // beside it, in the upper sideband
    double code = 0;     // 100 Hz on both sides
};

inline TimeTones rwm_at(int64_t second, double part) {
    const int64_t m = second / 60 % 30, s = second % 60;
    if (m < 8) return {1, 0, 0};
    if (m < 10) return {};
    if (s == 0) return {part < 0.5 ? 1.0 : 0.0, 0, 0};
    if (m < 20) return {part < 0.1 ? 1.0 : 0.0, 0, 0};
    return {part < 0.04 || std::fmod(part, 0.1) < 0.02 ? 1.0 : 0.0, 0, 0};
}

inline TimeTones bpm_at(int64_t second, double part) {
    return {1, part < (second % 60 ? 0.01 : 0.3) ? 0.45 : 0.0, 0};
}

inline TimeTones wwv_at(int64_t second, double part, const std::string& code) {
    const auto s = static_cast<size_t>(second % 60);
    TimeTones out{1, 0, 0.03};
    const double lasts = code[s] == '-' ? 0 : code[s] == '0' ? 0.2 : code[s] == '1' ? 0.5 : 0.8;
    if (part >= 0.03 && part < lasts) out.code = 0.09;
    if (s == 0)
        out.tone = part < 0.8 ? 0.47 : 0;
    else if (s != 29 && s != 59)
        out.tone = part < 0.005 ? 0.5 : 0;
    return out;
}

// name: RWM, BPM, WWV or WWVH. begins is when the sound begins, UTC.
inline Samples sent_time(const std::string& name, double begins, double s) {
    Samples out = silence(s);
    const double carrier_hz = name == "RWM" ? 1000 : 500,
                 tone_hz = carrier_hz + (name == "WWVH" ? 1200 : 1000);
    const double early = name == "BPM" ? 0.020 : 0;
    std::string code;
    int64_t minute = -1;
    for (size_t i = 0; i < out.size(); ++i) {
        const double t = static_cast<double>(i) / rate, utc = begins + t + early;
        const auto second = static_cast<int64_t>(std::floor(utc));
        const double part = utc - static_cast<double>(second);
        if (second / 60 != minute) {
            minute = second / 60;
            code = code_of(minute * 60);
        }
        const TimeTones now = name == "RWM"   ? rwm_at(second, part)
                              : name == "BPM" ? bpm_at(second, part)
                                              : wwv_at(second, part, code);
        const auto wave = [&](double hz) { return std::sin(2 * M_PI * std::fmod(hz * t, 1.0)); };
        double x = now.carrier * wave(carrier_hz) + now.tone * wave(tone_hz);
        if (now.code > 0) x += now.code * (wave(carrier_hz - 100) + wave(carrier_hz + 100));
        out[i] = static_cast<float>(0.3 * x);
    }
    return out;
}

// Noise on top, so that the carrier, while it's on, is snr_db above it in 2,500 Hz.
inline Samples carrier_in_noise(Samples s, double snr_db, unsigned seed = 1) {
    const double power = 0.3 * 0.3 / 2, all = power / std::pow(10, snr_db / 10) * (rate / 2.0) / 2500;
    const Samples n = noise(static_cast<double>(s.size()) / rate, static_cast<float>(std::sqrt(all)), seed);
    for (size_t i = 0; i < s.size(); ++i) s[i] += n[i];
    return s;
}
}  // namespace ox::digital
