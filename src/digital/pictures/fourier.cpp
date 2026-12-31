#include "fourier.hpp"

#include <numbers>
#include <utility>

namespace ox::digital {
void fourier(std::vector<std::complex<double>>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t size = 2; size <= n; size <<= 1) {
        const std::complex<double> step = std::polar(1.0, -2 * std::numbers::pi / static_cast<double>(size));
        for (size_t from = 0; from < n; from += size) {
            std::complex<double> turn(1, 0);
            for (size_t k = 0; k < size / 2; ++k) {
                const std::complex<double> a = x[from + k], b = x[from + k + size / 2] * turn;
                x[from + k] = a + b;
                x[from + k + size / 2] = a - b;
                turn *= step;
            }
        }
    }
}
}  // namespace ox::digital
