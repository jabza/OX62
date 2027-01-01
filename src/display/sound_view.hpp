#pragma once
// Settings, Display, Sound view: what you hear as a picture, at the right of the waterfall. It counts its
// spectrum itself, from the sound of the receiver.
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "common/sound.hpp"
#include "draw.hpp"
#include "known.hpp"
#include "signals.hpp"

namespace ox {
struct SoundFrameLook {
    int highest_hz = 0;  // at the right end; 0 is no picture
    bool operator==(const SoundFrameLook&) const = default;
};

class SoundView {
public:
    static constexpr Box box{590, 0, 204, 0};  // x and width; how high it is depends on the waterfall
    static constexpr int rate = 12'000;  // up to 6 kHz, which is all a filter lets through but FM radio's

    SoundView(Services& services, const Known& known, lv_obj_t* parent, std::function<void()> news);
    void show(int waterfall_top);  // before every picture
    bool on() const { return on_; }
    void hear(std::span<const float> sound);
    void paint(const Place& place, double behind_s);

private:
    struct Through {
        double low, high;
    };
    Through through() const;
    int highest_hz() const;
    void add(int64_t time_us, const std::vector<float>& db);

    Services& services_;
    const Known& known_;
    std::function<void()> news_;
    bool on_ = false;
    std::unique_ptr<Listener> listener_;
    std::unique_ptr<Signals> signals_;
    std::vector<float> sound_;  // what the next line needs
    uint64_t lines_ = 0;
    std::string shows_;
    Drawn<SoundFrameLook> frame_;
};
}  // namespace ox
