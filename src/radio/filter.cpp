#include "filter.hpp"

#include <algorithm>
#include <array>

namespace ox::radio {
namespace {
struct Kind {
    bool centred;
    int narrowest, widest;       // the whole width, or for voice and digital the highest edge
    std::array<Edges, 3> start;  // the widths are in high_hz
};
const Kind& kind_of(Group g) {
    static const Kind voice{false, 50, 6000, {{{100, 2600}, {200, 2400}, {300, 2100}}}},
        digital{false, 50, 6000, {{{50, 3150}, {1250, 1750}, {1400, 1600}}}},
        morse{true, 50, 2000, {{{0, 500}, {0, 250}, {0, 150}}}},
        am{true, 2000, 12000, {{{0, 8000}, {0, 5000}, {0, 4000}}}},
        fm{true, 4000, 15000, {{{0, 8000}, {0, 6000}, {0, 5000}}}},
        fm_radio{true, 4000, 16000, {{{0, 16000}, {0, 8000}, {0, 6000}}}};
    switch (g) {
        case Group::voice:
            return voice;
        case Group::digital:
            return digital;
        case Group::morse:
            return morse;
        case Group::am:
            return am;
        case Group::fm:
            return fm;
        case Group::fm_radio:
            break;
    }
    return fm_radio;
}
}  // namespace

Filter filter_by_hand(Edges wanted, Group group) {
    const Kind& k = kind_of(group);
    // A sum of two could be more than fits.
    wanted.low_hz = std::clamp(wanted.low_hz, -k.widest, k.widest);
    wanted.high_hz = std::clamp(wanted.high_hz, -k.widest, k.widest);
    if (k.centred) {
        const int half = std::clamp(wanted.high_hz - wanted.low_hz, k.narrowest, k.widest) / 2;
        return {0, {-half, half}};
    }
    const int low = std::clamp(wanted.low_hz, 0, k.widest - k.narrowest);
    return {0, {low, std::clamp(wanted.high_hz, low + k.narrowest, k.widest)}};
}

Edges edges_of(const Filter& f, Group group, const Options& options) {
    if (f.preset < 1 || f.preset > 3) return filter_by_hand(f.by_hand, group).by_hand;
    const Edges start = kind_of(group).start[static_cast<size_t>(f.preset - 1)];
    const std::string name =
        "filter." + std::string(group_name(group)) + "." + std::to_string(f.preset) + ".";
    if (kind_of(group).centred) {
        const int width = options.get(name + "width_hz", start.high_hz);
        return filter_by_hand({-width / 2, width / 2}, group).by_hand;
    }
    return filter_by_hand(
               {options.get(name + "low_hz", start.low_hz), options.get(name + "high_hz", start.high_hz)},
               group)
        .by_hand;
}

Edges chip_edges(Edges e, Group group, int tone_hz) {
    if (group != Group::morse) return e;
    return {tone_hz + e.low_hz, tone_hz + e.high_hz};
}
}  // namespace ox::radio
