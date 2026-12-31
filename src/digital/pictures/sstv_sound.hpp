#pragma once
// What was heard, as SSTV Next's receiver wants it: the frequency at every moment, once through a wide and
// once through a narrow filter, and how strong the header's tones were in each millisecond.
//
// It takes 16 bytes for each sample: 11.5 MB for a minute.
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

struct fmdemod;
struct tonespec;
struct sstv_fbuf;

namespace ox::digital {
class SstvSound {
public:
    SstvSound();
    ~SstvSound();
    SstvSound(const SstvSound&) = delete;
    SstvSound& operator=(const SstvSound&) = delete;

    void hear(std::span<const float> samples);

    // Samples are counted from the first one that was ever heard, and stay so when old ones are let go.
    int64_t first() const { return first_; }
    int64_t end() const { return first_ + static_cast<int64_t>(wide_.size()); }
    void let_go_before(int64_t sample);
    void make_room(int64_t samples);  // so that it needn't move while a picture comes in

    // For SSTV Next's functions, whose samples are counted from first(). It holds until the next change.
    struct Look;
    std::unique_ptr<Look> look(const std::function<bool()>& ending) const;

private:
    std::unique_ptr<fmdemod, void (*)(fmdemod*)> wide_filter_, narrow_filter_;
    std::unique_ptr<tonespec, void (*)(tonespec*)> tones_filter_;
    int64_t first_ = 0;
    std::vector<float> wide_, narrow_, baseband_;
    std::vector<float> tones_;  // the rows since tones_from_
    int64_t tones_from_ = -1;   // in milliseconds
};
}  // namespace ox::digital
