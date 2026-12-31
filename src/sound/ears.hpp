#pragma once
// For the tests: hears what comes out of a place that sound is played to, like the wire to the radio chip.
#include <cmath>
#include <cstdlib>
#include <mutex>

#include "check.hpp"
#include "common/sound.hpp"
#include "wait.hpp"

namespace ox {
constexpr int ears_rate = 48000;

class Ears {
public:
    Ears(Loop& loop, const std::string& sink) : loop_(loop), sink_(sink) { listen(); }

    // Returns once it hears something, if only silence. Again after PipeWire was away.
    void listen() {
        const size_t before = count();
        for (int i = 0; i < 10 && count() == before; ++i) {
            // Makes PipeWire give this stream what the sink plays, instead of looking for a microphone.
            setenv("PIPEWIRE_PROPS", "{ stream.capture.sink = true }", 1);
            listener_ = std::make_unique<Listener>(sink_, ears_rate, [this](std::span<const float> s) {
                std::lock_guard lock(mutex_);
                heard_.insert(heard_.end(), s.begin(), s.end());
            });
            unsetenv("PIPEWIRE_PROPS");
            wait_for(loop_, 1500, [&] { return count() > before; });
        }
        CHECK(count() > before);
    }

    // Everything so far, and from now on.
    std::vector<float> heard() const {
        std::lock_guard lock(mutex_);
        return heard_;
    }
    size_t count() const {
        std::lock_guard lock(mutex_);
        return heard_.size();
    }

private:
    Loop& loop_;
    const std::string sink_;
    mutable std::mutex mutex_;
    std::vector<float> heard_;
    std::unique_ptr<Listener> listener_;
};

inline std::vector<float> tone(double hz, double seconds, int rate, float level = 0.5f) {
    std::vector<float> s(static_cast<size_t>(seconds * rate));
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = level * static_cast<float>(std::sin(2 * M_PI * hz * static_cast<double>(i) / rate));
    return s;
}

// How strong one tone is in a piece of sound: its level, 0 when it isn't there.
inline float level_of(std::span<const float> s, double hz, int rate = ears_rate) {
    double re = 0, im = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const double a = 2 * M_PI * hz * static_cast<double>(i) / rate;
        re += s[i] * std::cos(a);
        im += s[i] * std::sin(a);
    }
    return s.empty() ? 0 : static_cast<float>(2 * std::hypot(re, im) / static_cast<double>(s.size()));
}

// The part from the first to the last sample that is louder than the limit.
struct Loud {
    size_t from = 0, to = 0;
    size_t length() const { return to - from; }
};
inline Loud loud_part(std::span<const float> s, float limit = 0.02f) {
    Loud l{s.size(), 0};
    for (size_t i = 0; i < s.size(); ++i)
        if (std::fabs(s[i]) > limit) {
            l.from = std::min(l.from, i);
            l.to = i + 1;
        }
    if (!l.to) l.from = 0;
    return l;
}
}  // namespace ox
