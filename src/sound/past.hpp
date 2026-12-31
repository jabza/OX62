#pragma once
// The last minute of what the receiver heard, in memory, to hear again or to begin a recording with. While
// the speaker plays something else and while the radio sends, there is no receiver: that leaves a hole.
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <span>
#include <vector>

namespace ox {
// Moments are counted in samples since the start. Filled on the loop, read on PipeWire's thread.
class Past {
public:
    static constexpr int rate = 24000;
    static constexpr int keeps_s = 60;
    struct Hole {
        uint64_t from, to;
    };

    void add(std::span<const int16_t> samples) {
        std::lock_guard lock(mutex_);
        for (const int16_t s : samples) ring_[now_++ % ring_.size()] = s;
    }
    void add_hole(size_t samples) {
        if (holes_.empty() || holes_.back().to != now_) holes_.push_back({now_, now_});
        add(std::vector<int16_t>(samples));
        holes_.back().to = now_;
    }
    uint64_t now() const {
        std::lock_guard lock(mutex_);
        return now_;
    }
    // The moment this long ago, or the oldest there is.
    uint64_t ago(double seconds) const {
        std::lock_guard lock(mutex_);
        const auto want = static_cast<uint64_t>(std::clamp(seconds, 0.0, double{keeps_s}) * rate);
        return now_ - std::min({want, now_, uint64_t{ring_.size()}});
    }
    // What was heard between two moments, as far as it's still there.
    std::vector<int16_t> between(uint64_t from, uint64_t to) const {
        std::lock_guard lock(mutex_);
        to = std::min(to, now_);
        from = std::max(from, now_ - std::min(now_, uint64_t{ring_.size()}));
        std::vector<int16_t> out;
        for (; from < to; ++from) out.push_back(ring_[from % ring_.size()]);
        return out;
    }

    // The same for a file, where a hole is only half a second.
    std::vector<int16_t> for_file(uint64_t from, uint64_t to) const {
        std::vector<int16_t> out;
        const auto add = [&](const std::vector<int16_t>& s) { out.insert(out.end(), s.begin(), s.end()); };
        for (const Hole& h : holes_) {
            if (h.to <= from || h.from >= to) continue;
            add(between(from, h.from));
            const uint64_t length = std::min(h.to, to) - std::max(h.from, from);
            out.resize(out.size() + static_cast<size_t>(std::min(length, uint64_t{rate / 2})));
            from = h.to;
        }
        add(between(from, to));
        return out;
    }
    // Those that are in the last minute, the oldest first.
    std::vector<Hole> holes() {
        const uint64_t oldest = ago(keeps_s);
        std::erase_if(holes_, [&](const Hole& h) { return h.to <= oldest; });
        auto out = holes_;
        if (!out.empty()) out[0].from = std::max(out[0].from, oldest);
        return out;
    }

private:
    mutable std::mutex mutex_;
    std::vector<int16_t> ring_ = std::vector<int16_t>(size_t{rate} * keeps_s);
    uint64_t now_ = 0;
    std::vector<Hole> holes_;  // only used on the loop
};
}  // namespace ox
