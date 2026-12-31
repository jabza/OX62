#include "rules.hpp"

#include <algorithm>
#include <cmath>

namespace ox::radio {
namespace {
constexpr double most = 8, most_on_battery = 5;

bool within(int64_t hz, int64_t from, int64_t to) {
    return hz >= from && hz <= to;
}

// Whether the frequency alone allows it.
std::optional<std::string> why_not_here(const Situation& s) {
    if (s.mode == Mode::wfm || (!s.transverter && s.hz > 55'000'000))
        return "FM radio and airband are only for listening.";
    if (!within(s.chip_hz, 100'000, 55'000'000)) return "The radio can only send from 0.1 to 55 MHz.";
    // Where a transverter works is set by hand, and the ham list has nothing above 54 MHz.
    if (!s.anywhere && !s.transverter && !in_ham_band(s.hz))
        return "This is outside the ham bands. TX allowed is in Settings, under Transmit.";
    return {};
}
}  // namespace

std::optional<std::string> why_not(const Situation& s) {
    if (s.rx_only) return "RX only is on, so nothing can be sent.";
    if (s.receive_only) return "An app has the radio for listening only.";
    if (s.tone_only()) return "The trainer is on, so your key only makes a tone.";
    return why_not_here(s);
}

chip::BandTable band_table(const Situation& s, const chip::BandSwitches& factory,
                           std::span<const Range> ranges) {
    if (s.rx_only) return {};  // shut: no band at all
    chip::BandTable t{false, factory};
    // While only listening the table stays as the factory made it, so the key can still sound its tone.
    if (s.receive_only || s.tone_only() || why_not_here(s)) return t;
    if (s.anywhere) {
        t.open = true;
        return t;
    }
    for (size_t i = 0; i < ranges.size() && i < factory.size(); ++i)
        if (factory[i] && within(s.chip_hz, ranges[i].from_hz, ranges[i].to_hz)) return t;
    t.open = true;  // our list has more ham bands than the chip's
    return t;
}

double watts(const Situation& s, const Power& p) {
    if (why_not(s)) return 0;
    double w = std::min({p.wanted, p.max, p.on_battery ? most_on_battery : most});
    if (p.digital) w = std::min(w, p.digital_max);
    if (p.transverter) w = std::min(w, *p.transverter);
    if (p.protection) w = std::min(w, *p.protection);
    return std::isfinite(w) ? std::max(w, 0.0) : 0;
}

bool same_band(int64_t a_hz, int64_t b_hz) {
    if (std::abs(a_hz - b_hz) <= 1'000'000) return true;  // no two ham bands are this close
    return std::ranges::any_of(ham_ranges(), [&](const Range& r) {
        return within(a_hz, r.from_hz, r.to_hz) && within(b_hz, r.from_hz, r.to_hz);
    });
}

Limits limits(bool from_web, bool by_web_server, int hold_ms, double at_most_s, bool tuner) {
    // A page renews its hold several times a second, and the radio has to stop within one second without it.
    // Sending looks every 100 ms, so this is a little less.
    constexpr Millis longest_hold{900}, longest{180'000}, longest_tuning{30'000};
    Limits l;
    if (hold_ms > 0) l.hold = Millis(std::clamp(hold_ms, 100, 60'000));
    if (at_most_s > 0) l.most = Millis(std::llround(std::min(at_most_s, 86'400.0) * 1000));
    // A page's own sending always has to be held, also when it forgot to say so. A message or a text ends by
    // itself.
    if (by_web_server) l.hold = std::min(l.hold.value_or(longest_hold), longest_hold);
    if (from_web) l.most = std::min(l.most.value_or(longest), longest);
    // It ends by itself, but one that is broken would send its carrier for ever.
    if (tuner) l.most = std::min(l.most.value_or(longest_tuning), longest_tuning);
    return l;
}
}  // namespace ox::radio
