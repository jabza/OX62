#include "filter_knob.hpp"

#include <algorithm>
#include <cmath>

#include "words.hpp"

namespace ox {
namespace {
struct Kind {
    std::array<const char*, 3> names;
    int step_hz;  // of the width
    bool centred;
    std::array<int, 3> low_hz, high_hz;  // how the presets start, as in data/settings.json
};
const Kind& kind_of(Group group) {
    static const std::array<Kind, 6> kinds{
        {{{"Default", "DX", "Crowded"}, 100, false, {100, 200, 300}, {2600, 2400, 2100}},  // voice
         {{"Default", "Crowded", "Weak"}, 50, true, {}, {500, 250, 150}},                  // morse
         {{"Default", "PSK", "WSPR"}, 100, false, {50, 1250, 1400}, {3150, 1750, 1600}},   // digital
         {{"Default", "Crowded", "Weak"}, 500, true, {}, {8000, 5000, 4000}},              // am
         {{"Default", "Narrow", "Weak"}, 500, true, {}, {8000, 6000, 5000}},               // fm
         {{"Default", "Crowded", "DX"}, 1000, true, {}, {16000, 8000, 6000}}}};            // fm radio
    return kinds[size_t(group)];
}
constexpr int highest_hz = 6000;  // of voice and digital: beyond it Radio would make the filter narrower
constexpr int shift_step_hz = 50;

// No filter goes further from the signal, whatever a service says, and sums of these always fit.
int edge(int hz) {
    return std::clamp(hz, -1'000'000, 1'000'000);
}
}  // namespace

Group FilterKnob::group() const {
    const auto mode = mode_from(known_.radio.get("mode", "usb"));
    return group_of(mode.value_or(Mode::usb));
}

FilterKnob::Edges FilterKnob::told() const {
    return {edge(known_.radio.get("low_hz", 0)), edge(known_.radio.get("high_hz", 0))};
}

FilterKnob::Edges FilterKnob::preset(int n) const {
    const Kind& kind = kind_of(group());
    const std::string name = std::string("filter.") + group_name(group()) + "." + std::to_string(n) + ".";
    const auto i = size_t(n - 1);
    if (!kind.centred)
        return {edge(services_.setting(name + "low_hz", kind.low_hz[i])),
                edge(services_.setting(name + "high_hz", kind.high_hz[i]))};
    const int width = edge(services_.setting(name + "width_hz", kind.high_hz[i]));
    return {-width / 2, width - width / 2};
}

void FilterKnob::follow() {
    wished_.follow(told());
    if (const int n = known_.radio.get("preset", 0); n >= 1 && n <= 3) last_preset_[size_t(group())] = n;
}

std::array<FilterKnob::Preset, 3> FilterKnob::presets() const {
    std::array<Preset, 3> out;
    const int on = wished_.waits() ? 0 : known_.radio.get("preset", 0);
    for (int n = 1; n <= 3; ++n) {
        const Edges edges = preset(n);
        out[size_t(n - 1)] = {tr(kind_of(group()).names[size_t(n - 1)]), edges.high - edges.low, on == n};
    }
    return out;
}

void FilterKnob::use(int n) {
    wished_.forget();
    services_.listen("Radio", "filter", {{"preset", n}});
}

void FilterKnob::ask(Edges edges) {
    if (edges == now()) return;
    wished_.ask(edges);
    services_.listen("Radio", "filter", {{"low_hz", edges.low}, {"high_hz", edges.high}},
                     [this, edges](const json&) {
                         // Radio may have made something else of it. That is what counts, unless the knob has
                         // moved on since.
                         if (now() == edges) wished_.forget();
                     });
}

void FilterKnob::widen(const Turn& turn) {
    const Kind& kind = kind_of(group());
    Edges edges = now();
    const int clicks = turn.quick && !kind.centred ? 5 * turn.clicks : turn.clicks;
    const int width = std::max(edges.high - edges.low + clicks * kind.step_hz, kind.step_hz);
    const int middle = edges.middle();
    edges.low = middle - width / 2;
    if (!kind.centred) edges.low = std::max(edges.low, 0);  // from there on it only grows upwards
    edges.high = edges.low + width;
    if (!kind.centred) edges.high = std::min(edges.high, highest_hz);
    ask(edges);
}

bool FilterKnob::can_shift() const {
    return !kind_of(group()).centred;
}

int FilterKnob::shift_hz() const {
    return can_shift() ? now().middle() - preset(last_preset_[size_t(group())]).middle() : 0;
}

void FilterKnob::shift(const Turn& turn) {
    Edges edges = now();
    // As far as the edges allow, and never narrower for it.
    const int by = std::clamp((turn.quick ? 5 : 1) * turn.clicks * shift_step_hz, -std::max(edges.low, 0),
                              std::max(highest_hz - edges.high, 0));
    ask({edges.low + by, edges.high + by});
}
}  // namespace ox
