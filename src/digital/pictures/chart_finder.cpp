#include "chart_finder.hpp"

#include <algorithm>
#include <new>
#include <utility>

#include "digital/reader.hpp"

namespace ox::digital {
namespace {
constexpr double before_s = 20;     // the start tone and the first black lines, from before it was sure
constexpr double next_start_s = 8;  // the same of the next chart, which isn't this one's
constexpr int most_lines = 3600;    // 30 minutes. The longest charts take 20
constexpr int fewest_lines = 20;
constexpr int more_after_stop = 3 * rate;  // of the stop tone: finish_chart() needs three whole lines of it
}  // namespace

ChartFinder::ChartFinder(bool under_way, std::function<void(ChartNow)> drawn)
    : drawn_(std::move(drawn)), decoder_(wefax_decoder_create(), wefax_decoder_destroy) {
    if (!decoder_) throw std::bad_alloc();
    const auto on_line = [](const uint8_t* dots, unsigned n, unsigned, void* self) {
        static_cast<ChartFinder*>(self)->line({dots, n});
    };
    wefax_decoder_set_row_callback(decoder_.get(), on_line, this);
    if (under_way) wefax_decoder_auto_join(decoder_.get());
}

void ChartFinder::hear(double time, std::span<const float> samples) {
    // The sound first: when a new chart is noticed, what was heard of it is all there.
    sound_.hear(samples);
    wefax_decoder_process(decoder_.get(), samples.data(), static_cast<unsigned>(samples.size()));
    const uint32_t begun = wefax_decoder_auto_start_generation(decoder_.get());
    if (wefax_decoder_auto_fax_confirmed(decoder_.get()) && begun != begun_) {
        begun_ = begun;
        begin(time);
    }
    if (!coming_) return sound_.keep_only(before_s);
    if (wefax_decoder_auto_stop_detected(decoder_.get())) after_stop_ += std::ssize(samples);
    if (after_stop_ >= more_after_stop || lines() >= most_lines) return end();
    if (lines() - drawn_lines_ >= std::max(20, lines() / 20)) draw(false);
}

void ChartFinder::line(std::span<const uint8_t> dots) {
    if (coming_) dots_.insert(dots_.end(), dots.begin(), dots.end());
}

void ChartFinder::begin(double time) {
    if (coming_) {
        // Its sound is cut where the next one's tone began, and that one gets the rest.
        std::vector<int16_t> next = sound_.last(before_s);
        sound_.drop_last(next_start_s);
        draw(true);
        sound_.put_back(std::move(next));
    }
    coming_ = true;
    ++number_;
    time_ = time;
    dots_.clear();
    drawn_lines_ = 0;
}

void ChartFinder::draw(bool ended) {
    drawn_lines_ = lines();
    ChartNow now{number_, time_, Raster(chart_width, lines(), 1), ended, {}};
    now.picture.dots = dots_;
    if (ended) now.sound = sound_.take();
    drawn_(std::move(now));
}

void ChartFinder::end() {
    if (std::exchange(coming_, false) && lines() >= fewest_lines) draw(true);
    dots_.clear();
    after_stop_ = 0;
    sound_.keep_only(0);
    wefax_decoder_reset(decoder_.get());
    begun_ = 0;
}

void ChartFinder::moved() {
    end();
    wefax_decoder_reset(decoder_.get());  // once more: a stop tone that was heard counts no longer
}
}  // namespace ox::digital
