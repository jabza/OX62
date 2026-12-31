#pragma once

namespace ox {
struct Box {
    int x = 0, y = 0, w = 0, h = 0;  // dots of the screen, from the top left
    bool operator==(const Box&) const = default;
};

// A part of the band, or of the sound: what's on the screen, or where a line of the spectrum came from.
struct View {
    double centre_hz = 0, span_hz = 0;
    bool operator==(const View&) const = default;
    // A service can say anything. Outside of this there is nothing to draw, and a step can be too small to
    // get anywhere.
    bool sane() const { return centre_hz >= 0 && centre_hz <= 1e11 && span_hz >= 1 && span_hz <= 1e9; }
    double x_of(double hz, const Box& box) const {
        return box.x + box.w / 2. + (hz - centre_hz) * box.w / span_hz;
    }
};
}  // namespace ox
