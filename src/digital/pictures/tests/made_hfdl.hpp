#pragma once
// HFDL as an aircraft sends it, made by ourselves from the public standard (ICAO Annex 10, volume III,
// chapter 11): 600 bits a second, one slot.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <string>
#include <vector>

#include "made_sound.hpp"

namespace ox::digital {
using Bytes = std::vector<uint8_t>;

inline uint16_t hfdl_check(const Bytes& b, uint16_t c) {
    for (const uint8_t x : b) {
        c ^= x;
        for (int i = 0; i < 8; ++i) c = static_cast<uint16_t>(c & 1 ? c >> 1 ^ 0x8408 : c >> 1);
    }
    return c;
}

inline Bytes with_check(Bytes b, uint16_t begin = 0xFFFF, uint16_t turn = 0xFFFF) {
    const auto c = static_cast<uint16_t>(hfdl_check(b, begin) ^ turn);
    b.push_back(static_cast<uint8_t>(c & 255));
    b.push_back(static_cast<uint8_t>(c >> 8));
    return b;
}

// What an airliner's crew or its computers wrote.
inline Bytes acars_from(const std::string& registration, const std::string& flight, const std::string& text) {
    std::string s = "2" + std::string(7 - registration.size(), '.') + registration + "\x15" + "H1" + "3" +
                    "\x02" + "M01A" + flight + text + "\x03";
    Bytes out = with_check(Bytes(s.begin(), s.end()), 0, 0);
    out.push_back(0x7F);
    out.insert(out.begin(), {0x0D, 0xFF, 0xFF, 0x01});
    return out;
}

// A report of how well it hears the ground, with its flight and its place.
inline Bytes place_from(const std::string& flight, double lat, double lon) {
    Bytes b(47);
    b[0] = 0xFF;
    b[1] = 0xD1;
    for (size_t i = 0; i < 6; ++i) b[2 + i] = static_cast<uint8_t>(i < flight.size() ? flight[i] : ' ');
    const auto bits = [](double d) {
        return static_cast<uint32_t>(std::lround(d / 180 * 0x7FFFF)) & 0xFFFFF;
    };
    const uint64_t both = bits(lat) | static_cast<uint64_t>(bits(lon)) << 20;
    for (size_t i = 0; i < 5; ++i) b[8 + i] = static_cast<uint8_t>(both >> 8 * i);
    b.insert(b.begin(), 0x0D);
    return b;
}

// Up to 128 bytes in all.
inline Bytes from_aircraft(uint8_t aircraft, uint8_t ground, const std::vector<Bytes>& parts) {
    Bytes out{static_cast<uint8_t>(0x02 | parts.size() << 2),
              static_cast<uint8_t>(0x80 | ground),
              aircraft,
              0,
              0,
              0};
    std::vector<Bytes> checked;
    for (const Bytes& p : parts) checked.push_back(with_check(p));
    for (const Bytes& p : checked) out.push_back(static_cast<uint8_t>(p.size() - 1));
    out = with_check(out);
    for (const Bytes& p : checked) out.insert(out.end(), p.begin(), p.end());
    return out;
}

inline Samples sent_hfdl(const Bytes& payload) {
    using Dot = std::complex<double>;
    static const std::string a =
        "0101101110111100011101000101011100000011110110011000100100111001111100100000100011010101001101101001"
        "010000101"
        "100001100101111111";
    static const std::string m =
        "0111011011110100010110010111110001000000110011011000111001110101110000100110000010101011010010010100"
        "111100100"
        "011010100001111111";
    static const std::string t = "000100110101111";
    constexpr size_t segments = 72, chips = segments * 30, bits = chips / 2;
    std::vector<int> message;
    for (const uint8_t b : payload)
        for (int i = 0; i < 8; ++i) message.push_back(b >> i & 1);
    message.resize(bits);

    // Each bit becomes two, which depend on the six before it.
    std::vector<int> code;
    unsigned last = 0;
    for (const int b : message) {
        last = (last << 1 | static_cast<unsigned>(b)) & 127;
        for (const unsigned taps : {0x6Du, 0x4Fu}) code.push_back(__builtin_popcount(last & taps) & 1);
    }
    // Neighbours are sent far from one another.
    constexpr size_t rows = 40, columns = chips / rows;
    std::vector<size_t> in, out;
    for (size_t i = 0, r = 0, k = 0; i < chips; ++i) {
        in.push_back(r * columns + k);
        if (++r == rows) r = 0, k = (k + 1) % columns;
        k = (k + 17 * columns - 17) % columns;
    }
    for (size_t i = 0, r = 0, k = 0; i < chips; ++i) {
        out.push_back(r * columns + k);
        r = (r + 9) % rows;
        if (r == 0) k = (k + 1) % columns;
    }
    std::vector<int> table(chips), air;
    for (size_t i = 0; i < chips; ++i) table[out[i]] = code[i];
    for (const size_t i : in) air.push_back(table[i]);

    // Turned by a fixed row of bits, begun anew every 120.
    std::vector<int> scramble;
    while (scramble.size() < chips) {
        unsigned r = 0;
        const int begin[15] = {1, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 0, 1};
        for (int i = 0; i < 15; ++i) r |= static_cast<unsigned>(begin[i]) << i;
        for (int i = 0; i < 120; ++i) {
            const unsigned b = (r ^ r >> 14) & 1;
            r = (r << 1 | b) & 0x7FFF;
            scramble.push_back(static_cast<int>(b));
        }
    }
    std::vector<int> symbols(448);
    const auto known = [&](const std::string& s) {
        for (const char c : s) symbols.push_back(c - '0');
    };
    known(a), known(a);
    for (size_t i = 0; i < 142; ++i) symbols.push_back(m[(82 + i) % 127] - '0');
    for (int i = 0; i < 9; ++i) known(t);
    for (size_t s = 0; s < segments; ++s) {
        for (size_t i = 30 * s; i < 30 * s + 30; ++i) symbols.push_back(air[i] ^ scramble[i]);
        known(t);
    }

    // 1,800 symbols a second, made at 36,000 samples and then every third.
    constexpr double beta = 0.31;
    constexpr int each = 20, wide = 8 * each;
    std::vector<double> shape;
    for (int i = -wide; i <= wide; ++i) {
        const double x = static_cast<double>(i) / each;
        if (i == 0)
            shape.push_back(1 + beta * (4 / M_PI - 1));
        else
            shape.push_back(
                (std::sin(M_PI * x * (1 - beta)) + 4 * beta * x * std::cos(M_PI * x * (1 + beta))) /
                (M_PI * x * (1 - std::pow(4 * beta * x, 2))));
    }
    Samples sound;
    for (size_t i = 0; i < symbols.size() * each + 2 * wide; i += 3) {
        double x = 0;
        const size_t first = i < 2 * wide ? 0 : (i - 2 * wide + each - 1) / each;
        for (size_t s = first; s < symbols.size() && s * each <= i; ++s)
            x += (symbols[s] ? -1 : 1) * shape[i - s * each];
        const double phase = 2 * M_PI * 1440 * static_cast<double>(i) / 36'000;
        sound.push_back(static_cast<float>(0.2 * x * std::cos(phase)));
    }
    return sound;
}
}  // namespace ox::digital
