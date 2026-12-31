#include "volume.hpp"

#include <algorithm>

#include "moment.hpp"
#include "words.hpp"

namespace ox {
struct Job {
    const char *setting, *name;
    int start;
};
constexpr Job jobs[] = {
    {"radio.volume", "Volume", 30}, {"radio.squelch", "Squelch", 0}, {"radio.rf_gain", "RF gain", 100}};
constexpr uint32_t shown_ms = 2000;

KnobLook VolumeKnob::look() const {
    const Job& job = jobs[which_];
    if (which_ == 0 && known_.radio.get("muted", false)) return {tr(job.name), tr("Muted"), false};
    const int value = services_.setting(job.setting, job.start);
    return {tr(job.name), which_ == 1 && value == 0 ? tr("Off") : std::to_string(value), false};
}

void VolumeKnob::turn(int clicks) {
    const Job& job = jobs[which_];
    const int now = services_.setting(job.setting, job.start), next = std::clamp(now + clicks, 0, 100);
    if (next != now) services_.set(job.setting, next);
    if (which_ == 0 && known_.radio.get("muted", false)) services_.listen("Radio", "mute", {{"on", false}});
}

void VolumeKnob::touched() {
    touched_ = now_ms();
    ever_ = true;
}

bool VolumeKnob::shown() const {
    return ever_ && now_ms() - touched_ < shown_ms;
}
}  // namespace ox
