#pragma once
// Finds PSK and RTTY by their shape in the spectrum of the last few seconds. PSK is a hump as wide as its
// baud rate, and no bare carrier. RTTY is two tones the right distance apart, with less between them.
#include <vector>

#include "fourier.hpp"
#include "signals.hpp"

namespace ox::digital::text {
class Shapes : public Signals {
public:
    static Shapes psk(float baud) { return {true, baud, baud}; }
    static Shapes rtty(float baud, float shift_hz) { return {false, shift_hz, baud}; }

    void feed(std::span<const float> sound) override;
    std::vector<float> now() const override;

private:
    Shapes(bool psk, float width_hz, float baud);
    void look();
    float usual(int bin) const;
    float mean(float hz, float half_hz) const;
    float fits(int bin) const;
    float middle(int bin) const;

    static constexpr size_t size = 4096;
    bool psk_;
    float width_, baud_;
    Fourier fourier_{size};
    std::vector<float> last_, powers_;
    size_t heard_ = 0;
    int looks_ = 0;
};
}  // namespace ox::digital::text
