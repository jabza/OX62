#include "knob_jobs.hpp"

#include <algorithm>
#include <cmath>

#include "words.hpp"

namespace ox {
namespace {
// Those that are a number among the settings.
struct Number {
    KnobJobs::Job job;
    const char *name, *setting, *unit;
    double start, step, least, most;
};
using enum KnobJobs::Job;
constexpr Number numbers[] = {
    {watts, "TX power", "transmit.watts", " W", 5, .1, .1, 8},
    {brightness, "Brightness", "display.brightness", "%", 70, 5, 5, 100},
    {nr_strength, "NR strength", "radio.nr_strength", "", 20, 5, 0, 100},
    {nb_strength, "NB strength", "radio.nb_strength", "", 10, 5, 0, 100},
    {speed, "Speed", "morse.wpm", " wpm", 18, 1, 5, 50},
    {tone, "Tone", "morse.tone_hz", " Hz", 600, 10, 400, 1200},
    {tone_volume, "Tone volume", "morse.tone_volume", "", 30, 1, 0, 100},
    {break_in, "Break-in", "morse.break_in_ms", " ms", 200, 10, 0, 1000},
};
const Number* number_of(KnobJobs::Job job) {
    for (const Number& one : numbers)
        if (one.job == job) return &one;
    return nullptr;
}
// Never more power than the radio really uses. What was chosen is kept for when it's plugged in again.
double highest(const Number& one, const Services& services, const Known& known) {
    return one.job == watts ? known.most_watts(services) : one.most;
}
constexpr int longest_name = 160;  // of a memory, in the knob's box

// "5 W" and "2.5 W".
std::string short_number(double value) {
    const std::string text = number(value, 1);
    return text.ends_with(".0") ? text.substr(0, text.size() - 2) : text;
}

std::string signed_hz(int hz) {
    return (hz > 0 ? "+" : "") + std::to_string(hz) + " Hz";
}
}  // namespace

void KnobJobs::follow() {
    filter.follow();
    rit_.follow(known_.radio.get("rit_hz", 0));
    memories_.follow();
}

std::string KnobJobs::name(Job job) const {
    if (const Number* one = number_of(job)) return tr(one->name);
    switch (job) {
        case zoom:
            return tr("Zoom");
        case width:
            return tr("Filter width");
        case shift:
            return tr("Filter shift");
        case rit:
            return tr("RIT");
        default:
            return tr("Memories");
    }
}

std::string KnobJobs::value(Job job) const {
    if (const Number* one = number_of(job)) {
        const double now =
            std::min(services_.setting(one->setting, one->start), highest(*one, services_, known_));
        const std::string text = short_number(now) + one->unit;
        const bool stops_here = job == watts && known_.on_battery() && now >= Known::most_on_battery;
        return stops_here ? tr("{1}, the most on battery", {text}) : text;
    }
    switch (job) {
        case zoom:
            return "×" + std::to_string(services_.setting("radio.zoom", 4));
        case width:
            return filter.width_hz() > 0 ? span(filter.width_hz()) : "";
        case shift:
            return signed_hz(filter.shift_hz());
        case rit:
            return signed_hz(rit_.now(known_.radio.get("rit_hz", 0)));
        default:
            break;
    }
    const int here = memories_.here(), count = known_.memories.rows();
    if (here >= 0) return cut(field(known_.memories.row(here), "name", ""), Role::text, longest_name);
    return count ? tr("{1} saved", {std::to_string(count)}) : tr("None saved");
}

void KnobJobs::turn(const Turn& turn) {
    if (turn.knob == Knob::outer) {
        picked_.reset();
        listed_ = Job(std::clamp(int(listed_) + turn.clicks, int(zoom), int(brightness)));
        return;
    }
    if (const Number* one = number_of(job())) {
        // As in Settings: a long way goes five steps at a time when it's turned quickly.
        const bool far = turn.quick && (one->most - one->least) / one->step > 50;
        const double most = highest(*one, services_, known_);
        const double now = std::min(services_.setting(one->setting, one->start), most),
                     next = std::clamp(std::round(now / one->step + turn.clicks * (far ? 5 : 1)) * one->step,
                                       one->least, most);
        // 5.1 and not 5.1000000000000005.
        if (std::abs(next - now) > one->step / 100) services_.set(one->setting, std::round(next * 100) / 100);
        return;
    }
    switch (job()) {
        case zoom: {
            const int now = services_.setting("radio.zoom", 4), by = std::clamp(turn.clicks, -5, 5);
            const int next = std::clamp(by > 0 ? now << by : now >> -by, 1, 32);
            if (next != now) services_.set("radio.zoom", next);
            return;
        }
        case width:
            return filter.widen(turn);
        case shift:
            return filter.shift(turn);
        case rit: {
            const int next = rit_.now(known_.radio.get("rit_hz", 0)) + (turn.quick ? 50 : 10) * turn.clicks;
            rit_.ask(next);
            return services_.listen("Radio", "rit", {{"hz", next}}, [this, next](const json&) {
                if (rit_.now(known_.radio.get("rit_hz", 0)) == next) rit_.forget();
            });
        }
        default:
            return memories_.step(turn.clicks);
    }
}
}  // namespace ox
