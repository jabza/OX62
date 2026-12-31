#pragma once
// A plain fast Fourier transform.
#include <cmath>
#include <complex>
#include <span>
#include <utility>
#include <vector>

namespace ox::digital::text {
using Complex = std::complex<float>;

inline Complex turned(double turns) {
    return std::polar(1.f, static_cast<float>(2 * M_PI * turns));
}

class Fourier {
public:
    explicit Fourier(size_t size) {  // a power of two
        for (size_t i = 0; i < size / 2; ++i)
            turns_.push_back(turned(-static_cast<double>(i) / static_cast<double>(size)));
    }
    void operator()(std::span<Complex> x) const {
        const size_t size = x.size();
        for (size_t i = 1, j = 0; i < size; ++i) {
            size_t bit = size >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap(x[i], x[j]);
        }
        for (size_t length = 2; length <= size; length *= 2)
            for (size_t k = 0; k < length / 2; ++k) {
                const Complex turn = turns_[k * (size / length)];
                for (size_t i = k; i < size; i += length) {
                    const Complex a = x[i], b = x[i + length / 2] * turn;
                    x[i] = a + b;
                    x[i + length / 2] = a - b;
                }
            }
    }

private:
    std::vector<Complex> turns_;
};

// The usual bell, so that a loud signal doesn't spill over the whole band.
inline float bell(size_t i, size_t size) {
    return static_cast<float>(0.5 -
                              0.5 * std::cos(2 * M_PI * static_cast<double>(i) / static_cast<double>(size)));
}
}  // namespace ox::digital::text
