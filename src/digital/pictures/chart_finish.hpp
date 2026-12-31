#pragma once
// Draws a whole weather chart again, once all of it has been heard, better than line by line can. While it
// comes in, the tuning, the clock and where a line begins have to be guessed. Afterwards they can be
// measured:
//
//   tuning  black and white are two lines in the spectrum, 800 Hz apart. Up to 300 Hz off, and again every
//           20 s
//   clock   the right length of a line makes the columns of the chart sharpest, so nothing has to be
//           straightened by hand. Up to 4,000 parts in a million off
//   side    the white pulse in the black lines before the chart says where a line begins; else the end of the
//           black bar that many stations draw down the edge; else the column whose neighbours have least to
//           do with each other
//
// Moments when the signal is weak count for little. The ideas and several limits are those of
// wefax_decoder's dsp.py, decode.py and enhance.py (G7IZU, MIT: wefax/LICENSE-wefax_decoder-MIT.txt), the
// code is our own. Its rebuilding of broken lines is left out on purpose: a line that wasn't received must
// not be on a weather chart.
#include <complex>
#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <vector>

#include "raster.hpp"

namespace ox::digital {
constexpr int chart_width = 1809;

// Keeps the sound of a chart in little room: 1 MB a minute.
class ChartSound {
public:
    ChartSound();
    void hear(std::span<const float> samples);  // USB, tuned 1.5 kHz below the station's frequency
    void keep_only(double last_s);
    void drop_last(double s);
    std::vector<int16_t> last(double s) const;
    std::vector<int16_t> take() { return std::exchange(kept_, {}); }
    void put_back(std::vector<int16_t> sound) { kept_ = std::move(sound); }

private:
    std::vector<float> filter_;
    std::vector<std::complex<float>> waiting_;
    std::complex<double> turn_{1, 0}, step_;
    std::vector<int16_t> kept_;  // pairs, 4,000 a second
};

struct Chart {
    Raster picture;  // grey. No rows: there was no chart in it
    double tuned_off_hz = 0, clock_ppm = 0;
    float grain = 0;  // 7 is a good chart, over 14 a poor one
    bool side_known = false, whole_beginning = false, stopped = false;
};

// Takes seconds, and about 5 MB for each minute. ending is asked now and then: true, and it gives up.
Chart finish_chart(std::vector<int16_t> sound, const std::function<bool()>& ending);
}  // namespace ox::digital
