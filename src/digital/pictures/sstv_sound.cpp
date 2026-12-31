#include "sstv_sound.hpp"

#include <algorithm>

#include "sstv_look.hpp"

namespace ox::digital {
namespace {
constexpr int64_t ms = rate / 1000;
// The header takes 0.9 s, and it is looked for a little later than it was heard.
constexpr int64_t tones_kept_ms = 3000;
constexpr size_t row = TS_NB;
}  // namespace

SstvSound::SstvSound()
    : wide_filter_(fmdemod_new(rate), fmdemod_free),
      narrow_filter_(fmdemod_new_soft(rate), fmdemod_free),
      tones_filter_(ts_new(rate, fmdemod_delay(wide_filter_.get())), ts_free) {}

SstvSound::~SstvSound() = default;

void SstvSound::hear(std::span<const float> samples) {
    float tones[row];
    for (const float x : samples) {
        wide_.push_back(fmdemod_process(wide_filter_.get(), x));
        float re = 0, im = 0;
        fmdemod_baseband(wide_filter_.get(), &re, &im);
        baseband_.push_back(re);
        baseband_.push_back(im);
        narrow_.push_back(fmdemod_process(narrow_filter_.get(), x));
        const int64_t at = ts_process(tones_filter_.get(), x, tones);
        if (at < 0) continue;
        if (tones_from_ < 0) tones_from_ = at;
        tones_.insert(tones_.end(), tones, tones + row);
    }
    const auto rows = static_cast<int64_t>(tones_.size() / row);
    if (rows < 2 * tones_kept_ms) return;
    tones_.erase(tones_.begin(), tones_.begin() + (rows - tones_kept_ms) * static_cast<int64_t>(row));
    tones_from_ += rows - tones_kept_ms;
}

void SstvSound::let_go_before(int64_t sample) {
    const int64_t n = std::clamp<int64_t>(sample - first_, 0, end() - first_);
    for (auto* v : {&wide_, &narrow_}) {
        v->erase(v->begin(), v->begin() + n);
        v->shrink_to_fit();
    }
    baseband_.erase(baseband_.begin(), baseband_.begin() + 2 * n);
    baseband_.shrink_to_fit();
    first_ += n;
}

void SstvSound::make_room(int64_t samples) {
    wide_.reserve(static_cast<size_t>(samples));
    narrow_.reserve(static_cast<size_t>(samples));
    baseband_.reserve(static_cast<size_t>(2 * samples));
}

std::unique_ptr<SstvSound::Look> SstvSound::look(const std::function<bool()>& ending) const {
    auto out = std::make_unique<Look>();
    out->ending = ending;
    sstv_fbuf& narrow = out->narrow;
    narrow.f = narrow_.data();
    narrow.n = static_cast<long>(narrow_.size());
    narrow.fs = rate;
    sstv_fbuf& all = out->all;
    all = narrow;
    all.f = wide_.data();
    all.y = baseband_.data();
    all.soft = &narrow;
    all.T = tones_.data();
    all.tn = static_cast<long>(tones_.size() / row);
    all.tstep = ms;
    all.t0f = static_cast<double>(tones_from_ * ms - first_);
    all.who = out.get();
    all.ending = [](const void* who) { return static_cast<int>(static_cast<const Look*>(who)->ending()); };
    return out;
}
}  // namespace ox::digital
