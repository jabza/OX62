#pragma once
// How strong each frequency is in a piece of sound.
#include <complex>
#include <vector>

namespace ox::digital {
// In place. The size is a power of two; the second half is what lies below 0 Hz.
void fourier(std::vector<std::complex<double>>& x);
}  // namespace ox::digital
