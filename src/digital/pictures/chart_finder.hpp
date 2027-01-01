#pragma once
// Weather charts out of sound, line by line while they come in. A chart begins with a start tone and black
// lines, and ends with a stop tone. No thread and no file: chart_reader.hpp and charts.hpp have those.
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

#include "chart_finish.hpp"
#include "raster.hpp"
#include "wefax/wefax.hpp"

namespace ox::digital {
struct ChartNow {
    int number = 0;   // of the chart, so that one that is drawn again is known
    double time = 0;  // when it began, UTC
    Raster picture;   // grey, as far as it has come
    bool ended = false;
    std::vector<int16_t> sound;  // when it has ended: all of it, for finish_chart()
};

class ChartFinder {
public:
    // under_way: takes the chart that is on the air now, from wherever it is.
    ChartFinder(bool under_way, std::function<void(ChartNow)> drawn);

    void hear(double time, std::span<const float> samples);
    void end();    // nothing more comes of the one that is coming in
    void moved();  // the same, and forgets what was heard

private:
    int lines() const { return static_cast<int>(dots_.size() / chart_width); }
    void line(std::span<const uint8_t> dots);
    void begin(double time);
    void draw(bool ended);

    std::function<void(ChartNow)> drawn_;
    std::unique_ptr<wefax_decoder_t, void (*)(wefax_decoder_t*)> decoder_;
    ChartSound sound_;
    bool coming_ = false;
    uint32_t begun_ = 0;  // the decoder's count of beginnings
    int number_ = 0, drawn_lines_ = 0;
    int64_t after_stop_ = 0;  // samples
    double time_ = 0;
    std::vector<uint8_t> dots_;
};
}  // namespace ox::digital
