#pragma once
// NavTex as a station sends it, made by ourselves.
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "made_sound.hpp"

namespace ox::digital {
constexpr uint8_t navtex_idle_1 = 0x78, navtex_idle_2 = 0x33;

// Seven bits a letter, the first one highest.
inline std::vector<uint8_t> navtex_codes(const std::string& text) {
    static const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", figures = "-?:~3~~~8~().,9014'57=2/6+";
    constexpr std::array<uint8_t, 26> codes{0x71, 0x27, 0x5C, 0x65, 0x35, 0x6C, 0x56, 0x4B, 0x59,
                                            0x74, 0x3C, 0x53, 0x4E, 0x4D, 0x47, 0x5A, 0x3A, 0x55,
                                            0x69, 0x17, 0x39, 0x1E, 0x72, 0x2E, 0x6A, 0x63};
    std::vector<uint8_t> out;
    bool in_letters = true;
    for (const char c : text) {
        if (c == '\n') {
            out.insert(out.end(), {0x0F, 0x1B});
        } else if (c == ' ') {
            out.push_back(0x1D);
        } else if (const auto l = letters.find(c); l != std::string::npos) {
            if (!in_letters) out.push_back(0x2D);
            in_letters = true;
            out.push_back(codes[l]);
        } else if (const auto f = figures.find(c); f != std::string::npos) {
            if (in_letters) out.push_back(0x36);
            in_letters = false;
            out.push_back(codes[f]);
        }
    }
    return out;
}

// Every letter goes out twice, the second time five places later. Before and after are idle signals.
inline Samples sent_navtex(const std::string& text, double off_hz = 0, bool swapped = false,
                           double idle_s = 6) {
    const std::vector<uint8_t> codes = navtex_codes(text);
    std::vector<uint8_t> places;
    for (int i = 0; i < static_cast<int>(idle_s / 0.14); ++i)
        places.insert(places.end(), {navtex_idle_2, navtex_idle_1});
    const size_t from = places.size();
    places.resize(from + 2 * codes.size() + 40);
    for (size_t i = from; i < places.size(); i += 2) places[i] = navtex_idle_2, places[i + 1] = navtex_idle_1;
    for (size_t i = 0; i < codes.size(); ++i) {
        places[from + 2 * i] = codes[i];      // first
        places[from + 2 * i + 5] = codes[i];  // and again
    }
    Samples out;
    double phase = 0;
    for (const uint8_t code : places)
        for (int bit = 6; bit >= 0; --bit) {
            const bool mark = (code >> bit & 1) != swapped;
            const double hz = 1000 + off_hz + (mark ? 85 : -85);
            for (int i = 0; i < rate / 100; ++i) {
                phase = std::fmod(phase + 2 * M_PI * hz / rate, 2 * M_PI);
                out.push_back(static_cast<float>(0.3 * std::sin(phase)));
            }
        }
    return out;
}
}  // namespace ox::digital
