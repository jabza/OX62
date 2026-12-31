#pragma once
// The volume knob: three things it changes, one after the other when it's pressed.
#include "known.hpp"
#include "tuning.hpp"

namespace ox {
class VolumeKnob {
public:
    VolumeKnob(Services& services, const Known& known) : services_(services), known_(known) {}
    KnobLook look() const;
    void turn(int clicks);
    void next() { which_ = (which_ + 1) % 3; }
    // Over an app there is no line for it, so it's shown for a moment after a touch.
    void touched();
    bool shown() const;

private:
    Services& services_;
    const Known& known_;
    int which_ = 0;
    uint32_t touched_ = 0;
    bool ever_ = false;
};
}  // namespace ox
