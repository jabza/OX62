#pragma once
// What something was over the last minute, for Playback.
#include <deque>
#include <optional>
#include <utility>

#include "moment.hpp"

namespace ox {
template <class T>
class Minute {
public:
    void note(T value) {
        const uint32_t now = now_ms();
        // The last one that is older stays, as it was still so at the beginning of the minute.
        while (kept_.size() > 1 && now - kept_[1].first > 61'000) kept_.pop_front();
        if (!kept_.empty() && kept_.back().first == now)
            kept_.back().second = std::move(value);
        else
            kept_.emplace_back(now, std::move(value));
    }
    // Nothing: that long ago it wasn't known yet.
    std::optional<T> ago(double seconds) const {
        const uint32_t now = now_ms(), back = uint32_t(seconds * 1000);
        for (auto it = kept_.rbegin(); it != kept_.rend(); ++it)
            if (now - it->first >= back) return it->second;
        return std::nullopt;
    }

private:
    std::deque<std::pair<uint32_t, T>> kept_;
};
}  // namespace ox
