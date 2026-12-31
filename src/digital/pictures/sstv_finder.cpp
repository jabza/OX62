#include "sstv_finder.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "clean.hpp"
#include "sstv_look.hpp"

namespace ox::digital {
namespace {
constexpr int64_t ms = rate / 1000;
constexpr int64_t look_every = 200 * ms;
constexpr int64_t draw_every = 2 * rate;
constexpr int64_t header_length = 660 * ms;  // from the middle of its long tone to its end, and a little more
constexpr int64_t header_settles = 40 * ms;  // so long after it, its place doesn't move any more

constexpr int64_t kept = 22 * rate;  // while nothing comes in
constexpr int64_t kept_most = 30 * rate;
constexpr int64_t lines_every = 5 * rate, lines_over = 20 * rate;
constexpr int64_t asked_every = rate, asked_over = 15 * rate;
constexpr int64_t room_after = 25 * rate;

constexpr int fewest_lines = 8;
// Measured: seven false pictures in an hour of something like speech had 22 % at most and were at -6 dB or
// worse. Twenty good ones that were joined late had 50 % or more, down to -3 dB.
constexpr double least_share = 0.4;
constexpr double least_snr = -5;

double line_length(const sstv_mode& m) {
    return sstv_line_ms(&m) * static_cast<double>(ms);
}

struct FreeImage {
    void operator()(image* i) const { image_free(i); }
};
using Image = std::unique_ptr<image, FreeImage>;

bool looks_right(const sstv_rxinfo& info, double lines) {
    return info.syncs >= fewest_lines && info.syncs >= least_share * lines && info.snr > least_snr;
}
}  // namespace

SstvFinder::SstvFinder(std::function<void(Drawn)> drawn, std::function<void()> nothing,
                       std::function<bool()> ending)
    : drawn_(std::move(drawn)), nothing_(std::move(nothing)), ending_(std::move(ending)) {}

void SstvFinder::hear(double time, std::span<const float> samples) {
    time_ = time - static_cast<double>(sound_.end()) / rate;
    sound_.hear(samples);
    if (sound_.end() - looked_ < look_every) return;
    looked_ = sound_.end();
    look();
}

void SstvFinder::start_now() {
    if (coming_) return;
    wanted_until_ = sound_.end() + asked_over;
    lines_looked_ = 0;
    look_for_lines();
}

void SstvFinder::moved() {
    if (coming_) draw(true);
    header_.reset();
    sound_.let_go_before(sound_.end());
    searched_ = lines_from_ = lines_looked_ = sound_.end();
}

void SstvFinder::look() {
    look_for_header();
    if (header_) take_header();
    if (coming_ && coming_->unsure) check_kind();
    if (!coming_ && !header_) look_for_lines();
    if (coming_ && sound_.end() - coming_->drawn_to >= draw_every) draw(false);
    if (!coming_ && sound_.end() - sound_.first() > kept_most) sound_.let_go_before(sound_.end() - kept);
}

// ---- With a header

void SstvFinder::look_for_header() {
    const auto look = sound_.look(ending_);
    const int64_t from = std::max(searched_, sound_.first());
    sstv_vis vis{};
    if (!sstv_vis_find(&look->all, static_cast<long>(from - sound_.first()), &vis)) {
        searched_ = std::max(searched_, sound_.end() - header_length);
        return;
    }
    const auto at = sound_.first() + std::llround(vis.img_start);
    if (at + header_settles > sound_.end()) return;
    searched_ = at;
    header_ = Header{vis, at};
}

void SstvFinder::take_header() {
    if (coming_) {
        // It ends the one that is coming in, unless that one's own lines go on after it.
        if (last_line_ > static_cast<double>(header_->at + 2 * rate)) header_.reset();
        if (!header_ || sound_.end() < header_->at + 4 * rate) return;
        draw(true);
        if (coming_) return;
    }
    const Header h = *header_;
    const sstv_mode* mode = h.vis.complete ? sstv_mode_by_vis(h.vis.code) : nullptr;
    if (!mode) {  // damaged: the first lines have to say what it is
        const auto look = sound_.look(ending_);
        sstv_vis vis = h.vis;
        vis.img_start = static_cast<double>(h.at - sound_.first());
        const int found = sstv_vis_resolve(&look->all, &vis, 0, &mode);
        if (!found) return;
        if (found < 0) mode = nullptr;
    }
    header_.reset();
    if (!mode) return;
    Coming c;
    c.mode = mode;
    c.begins = static_cast<double>(h.at);
    c.offset = h.vis.offset;
    c.header = true;
    if (h.vis.complete) c.unsure = h;
    begin(c);
}

// Two wrong bits can make another kind of a header, and then the lines don't fit.
void SstvFinder::check_kind() {
    const auto look = sound_.look(ending_);
    sstv_vis vis = coming_->unsure->vis;
    vis.img_start = static_cast<double>(coming_->unsure->at - sound_.first());
    const sstv_mode* mode = nullptr;
    const int found = sstv_vis_resolve(&look->all, &vis, 0, &mode);
    if (!found) return;
    coming_->unsure.reset();
    if (found < 0 || mode == coming_->mode) return;
    coming_->mode = mode;
    coming_->drawn_to = 0;
}

// ---- Without one

void SstvFinder::look_for_lines() {
    const bool asked = wanted_until_ > 0;
    const int64_t now = sound_.end();
    if (now - lines_looked_ < (asked ? asked_every : lines_every)) return;
    lines_looked_ = now;
    const int64_t from = std::max({sound_.first(), lines_from_, now - (asked ? asked_over : lines_over)});
    const auto look = sound_.look(ending_);
    const sstv_mode* mode = nullptr;
    double begins = 0;
    if (sstv_auto_find(&look->all, static_cast<long>(from - sound_.first()), 0, &mode, &begins)) {
        sstv_rxinfo info{};
        const Image image(sstv_decode(&look->all, mode, begins, NAN, &info));
        const double lines = (static_cast<double>(look->all.n) - begins) / line_length(*mode);
        if (asked ? info.syncs >= fewest_lines : looks_right(info, lines)) {
            Coming c;
            c.mode = mode;
            c.begins = begins + static_cast<double>(sound_.first());
            c.offset = NAN;
            c.asked = asked;
            return begin(c);
        }
    }
    if (asked && now >= wanted_until_) {
        wanted_until_ = 0;
        nothing_();
    }
}

// ---- Drawing

void SstvFinder::begin(Coming coming) {
    wanted_until_ = 0;
    coming.time = time_ + coming.begins / rate;
    sound_.let_go_before(static_cast<int64_t>(coming.begins) - rate);
    sound_.make_room(static_cast<int64_t>(sstv_nlines(coming.mode) * line_length(*coming.mode)) + room_after);
    last_line_ = coming.begins;
    coming_ = coming;
    ++number_;
}

void SstvFinder::draw(bool to_an_end) {
    const sstv_mode& mode = *coming_->mode;
    const auto look = sound_.look(ending_);
    const auto first = static_cast<double>(sound_.first()), now = static_cast<double>(sound_.end());
    sstv_rxinfo info{};
    const Image image(sstv_decode(&look->all, &mode, coming_->begins - first, coming_->offset, &info));
    if (ending_()) return;
    coming_->drawn_to = sound_.end();

    const int lines = sstv_nlines(&mode);
    const double line = info.line_ms * static_cast<double>(ms);
    const double here = std::clamp((now - coming_->begins) / line, 0.0, static_cast<double>(lines));
    last_line_ = coming_->begins + (info.last_sync + 1) * line;
    const double lost_s = (now - last_line_) / rate;
    const double patience_s = coming_->header ? 15 : std::max(5.0, 8 * line / rate);
    const bool all_here = now >= first + info.end + 60 * static_cast<double>(ms);
    const bool lost = to_an_end || (!all_here && lost_s > patience_s);

    Drawn d;
    d.number = number_;
    d.time = coming_->time;
    d.kind = mode.name;
    d.ended = all_here || lost;
    d.percent = static_cast<int>(here / lines * 100);
    d.left_s = d.ended ? 0 : (lines - here) * line / rate;
    d.complete = all_here && coming_->header && info.last_sync >= lines - 1 - lines / 20;
    if (d.ended) {
        const double until = lost ? info.last_sync + 1 : here;
        d.none = coming_->header || coming_->asked ? info.syncs < fewest_lines : !looks_right(info, until);
        lines_from_ = static_cast<int64_t>(lost ? last_line_ : now);
        lines_looked_ = sound_.end();
        coming_.reset();
    }
    if (!d.none) {
        d.picture = Raster(image->w, image->h);
        // Below the last line that was there is only noise.
        const int rows = lost ? std::min(image->h, (info.last_sync + 1) * mode.rows) : image->h;
        std::copy_n(image->px, static_cast<size_t>(rows) * image->w * 3, d.picture.dots.begin());
        if (d.ended) clean(d.picture, ending_);
        if (ending_()) return;
    }
    drawn_(std::move(d));
}
}  // namespace ox::digital
