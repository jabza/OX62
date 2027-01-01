// SPDX-License-Identifier: GPL-3.0-only
// Parts of this are from OpenX6X00 (https://github.com/Guru-RF/OpenX6X00), under the LGPL 2.1 or later.
// Section 3 of that licence allows the GPL instead, and here it's version 3. Changed for OX62 in December
// 2026.
//   src/screen_main.c: Copyright (c) 2022-2023 Belousov Oleg aka R1CBU

#include "tuning.hpp"

#include <algorithm>
#include <cmath>

#include "common/bus.hpp"

namespace ox::radio {
namespace {
constexpr int64_t gap_from = 55'000'000, gap_to = 87'500'000;

std::vector<int> steps_of(const std::string& name) {
    std::vector<int> steps{10, 100, 500, 1000, 5000, 10000, 25000, 100000};
    if (name == "radio.step_am_hz") steps.insert(steps.begin() + 5, 9000);
    if (name == "radio.step_fm_hz") steps.insert(steps.begin() + 6, 12500);
    return steps;
}

// A mode that can work there. FM radio's only does on its own band.
Mode fitting(Mode mode, int64_t hz) {
    if (mode != Mode::wfm || (hz >= 87'500'000 && hz <= 108'000'000)) return mode;
    if (needs_wr12(hz)) return Mode::fm;
    if (hz > 108'000'000) return Mode::am;
    return hz < 10'000'000 ? Mode::lsb : Mode::usb;
}
}  // namespace

// ---- What the radio does now

const Filter& Tuning::filter() const {
    static const Filter usual;
    if (over_.filter && over_.filter_group == group()) return *over_.filter;
    const auto it = place.filters.find(group());
    return it == place.filters.end() ? usual : it->second;
}

std::string Tuning::step_name() const {
    if (group() == Group::am && hz() >= 108'000'000 && hz() <= 137'000'000) return "radio.step_airband_hz";
    return "radio.step_" + std::string(group_name(group())) + "_hz";
}

int Tuning::step_hz() const {
    const std::string name = step_name();
    int start = 1000;
    if (group() == Group::morse || group() == Group::digital) start = 100;
    if (group() == Group::am || group() == Group::fm) start = 10'000;
    if (group() == Group::fm_radio) start = 100'000;
    if (name == "radio.step_airband_hz") start = 25'000;
    const int step = std::clamp(options_->get(name, start), 1, 100'000);
    if (!options_->get("radio.step_follows_zoom", false)) return step;
    const auto steps = steps_of(name);
    auto it = std::lower_bound(steps.begin(), steps.end(), step);
    for (int zoom = options_->get("radio.zoom", 4); zoom > 1 && it != steps.begin(); zoom /= 2) --it;
    return it == steps.end() ? step : std::min(*it, step);
}

int Tuning::next_step(int by) const {
    const auto steps = steps_of(step_name());
    const int now = options_->get(step_name(), step_hz());
    const auto n = static_cast<int>(steps.size());
    int i = static_cast<int>(std::lower_bound(steps.begin(), steps.end(), now) - steps.begin());
    i = ((i + (by < 0 ? -1 : 1)) % n + n) % n;
    return steps[static_cast<size_t>(i)];
}

std::vector<Transverter> Tuning::transverters() const {
    std::vector<Transverter> all;
    for (const char* n : {"1", "2"}) {
        const std::string name = "transverter." + std::string(n) + ".";
        const Transverter t{
            options_->get(name + "from_hz", int64_t{0}), options_->get(name + "to_hz", int64_t{0}),
            options_->get(name + "shift_hz", int64_t{0}), options_->get(name + "max_watts", 0.5)};
        if (options_->get(name + "on", false) && t.shift_hz > 0) all.push_back(t);
    }
    return all;
}

std::optional<Transverter> Tuning::transverter(int64_t hz) const {
    for (const Transverter& t : transverters())
        if (hz >= t.from_hz && hz <= t.to_hz) return t;
    return {};
}

// Who has a box for a band transmits there too, so that one goes first.
bool Tuning::on_wr12(int64_t hz) const {
    return needs_wr12(hz) && !transverter(hz);
}

int64_t Tuning::chip_hz(int64_t hz) const {
    const auto t = transverter(hz);
    return t ? hz - t->shift_hz : needs_wr12(hz) ? wr12_if_hz : hz;
}

bool Tuning::hears(int64_t hz) const {
    return can_receive(hz) || (wr12 && needs_wr12(hz));
}

std::vector<Range> Tuning::ranges() const {
    std::vector<Range> all{{100'000, gap_from}, {gap_to, 137'000'000}};
    if (wr12) all = {{100'000, 1'000'000'000}};
    for (const Transverter& t : transverters()) all.push_back({t.from_hz, t.to_hz});
    std::sort(all.begin(), all.end(), [](const Range& a, const Range& b) { return a.from_hz < b.from_hz; });
    std::vector<Range> apart;
    for (const Range& r : all)
        if (apart.empty() || r.from_hz > apart.back().to_hz)
            apart.push_back(r);
        else
            apart.back().to_hz = std::max(apart.back().to_hz, r.to_hz);
    return apart;
}

void Tuning::check(int64_t hz) const {
    if (transverter(hz)) {
        if (chip_hz(hz) < 100'000 || chip_hz(hz) > gap_from)
            throw Refused("The radio itself can't tune there. Check the transverter's shift in Settings.");
    } else if (!hears(hz)) {
        if (wr12) throw Refused("The radio tunes 0.1 MHz to 1 GHz.");
        throw Refused(needs_wr12(hz) ? "Only a WR12 can hear that, and none is ready."
                                     : "The radio tunes 0.1 to 55 MHz and 87.5 to 137 MHz.");
    }
}

// ---- Moving

// Where the band buttons come back to.
void Tuning::leave(const Spot& own) {
    if (const Band* b = band_at(own.hz, region)) place.bands[b->key()] = own;
}

// The one place where the dial moves.
void Tuning::move(Who who, Spot to, bool new_mode) {
    if (who == Who::borrower) {
        over_.hz = to.hz;
        if (new_mode) over_.mode = to.mode;
        return;
    }
    if (hz() != to.hz) rit_hz_ = 0;
    const int on = vfo();
    Spot& own = place.vfos[at()];
    remember_without_wr12(at(), to.hz);
    if (band_at(own.hz, region) != band_at(to.hz, region)) leave(own);
    // Where a person turned the knob is the person's place, also when a borrower had moved it before.
    over_.vfo.reset();
    over_.hz.reset();
    place.vfo = on;
    own.hz = to.hz;
    if (new_mode) own.mode = to.mode;
}

void Tuning::tune(Who who, int64_t hz, std::optional<Mode> mode, std::optional<int> vfo) {
    check(hz);
    if (mode && fitting(*mode, hz) != *mode)
        throw Refused("That mode is only for FM radio, 87.5 to 108 MHz.");
    if (vfo && *vfo != this->vfo()) {
        if (who == Who::borrower) throw Refused("Borrow that VFO first.");
        return tune_other(hz, mode);
    }
    if (mode) {
        usual_.moved(hz, region);
        move(who, {hz, *mode}, true);
        if (who == Who::person) over_.mode.reset();
        return;
    }
    const Mode before = this->mode();
    // On a band with a transverter people talk in SSB as well, so there it stays as it was.
    const auto usual = needs_wr12(hz) && transverter(hz) ? std::nullopt : usual_.tuned(hz, region);
    const Mode now = fitting(usual.value_or(before), hz);
    // A mode that a borrower holds stays, as it needs it.
    move(who, {hz, now}, usual || now != before);
}

void Tuning::tune_other(int64_t hz, std::optional<Mode> mode) {
    Spot& other = place.vfos[1 - at()];
    UsualMode crossing;
    crossing.moved(other.hz, region);
    if (!mode) mode = crossing.tuned(hz, region);
    remember_without_wr12(1 - at(), hz);
    other = {hz, fitting(mode.value_or(other.mode), hz)};
}

int64_t Tuning::past_the_gap(int64_t hz, int64_t from) const {
    if (wr12 || transverter(from) || transverter(hz) || hz <= gap_from || hz >= gap_to) return hz;
    return from <= gap_from ? gap_to : gap_from;
}

// How many steps a click is, from how quickly they come. From OpenX6X00's src/screen_main.c.
int Tuning::speed_up(int clicks, std::chrono::steady_clock::time_point now) {
    using Ms = std::chrono::duration<double, std::milli>;
    const double ms_a_click = Ms(now - std::exchange(last_click_, now)).count() / std::abs(clicks);
    const std::string how = options_->get<std::string>("radio.speed_up", "normal");
    // Not with large steps: 100 kHz turned fast would be 1.5 MHz a click.
    if (how == "off" || step_hz() > 5000 || ms_a_click > 500) return 1;
    const double k = 5 + 5 * options_->get("radio.speed_up_after", 3), ms = std::max(ms_a_click, 1.0);
    if (how == "strong") return static_cast<int>(std::min(std::exp2(0.5 + k / ms), 15.0));
    return static_cast<int>(std::min(std::exp2(0.5 + k / (2 * ms)), 6.0));
}

void Tuning::nudge(Who who, int clicks, bool fast, std::chrono::steady_clock::time_point now) {
    if (!clicks) return;
    clicks = std::clamp(clicks, -1000, 1000);
    const int64_t step = step_hz(), from = hz();
    const int64_t steps = int64_t{clicks} * (fast ? speed_up(clicks, now) : 1);
    // Down to a multiple first, so that the first click from in between lands on the nearest one that way.
    const int64_t below = from / step * step;
    const int64_t base = steps < 0 && below != from ? below + step : below;
    const int64_t to = past_the_gap(base + steps * step, from);
    if (!transverter(from) && !hears(to)) return;  // the end of the dial
    if (transverter(from) && !transverter(to)) return;
    tune(who, to);
}

void Tuning::rit(int hz) {
    if (over_.hz) throw Refused("RIT doesn't work while an app has the radio.");
    rit_hz_ = std::clamp(hz, -1500, 1500);
}

void Tuning::set_mode(Who who, Mode mode) {
    if (fitting(mode, hz()) != mode) throw Refused("That mode is only for FM radio, 87.5 to 108 MHz.");
    if (who == Who::borrower) {
        over_.mode = mode;
        return;
    }
    over_.mode.reset();
    place.vfos[at()].mode = mode;
}

void Tuning::go(Who who, const Band& band) {
    const auto it = place.bands.find(band.key());
    Spot to{band.start_hz, band.start_mode};
    if (it != place.bands.end() && it->second.hz >= band.from_hz && it->second.hz <= band.to_hz)
        to = it->second;
    tune(who, to.hz, to.mode);
}

std::vector<const Band*> Tuning::all_bands() const {
    std::vector<const Band*> all;
    for (const Band& b : bands(region)) all.push_back(&b);
    if (wr12)
        for (const Band& b : wr12_bands(region)) all.push_back(&b);
    std::stable_sort(all.begin(), all.end(),
                     [](const Band* a, const Band* b) { return a->from_hz < b->from_hz; });
    return all;
}

void Tuning::next_band(Who who, int by) {
    const bool all = options_->get<std::string>("radio.band_buttons", "ham") == "all";
    std::vector<const Band*> stops;
    for (const Band* b : all_bands())
        if (all ? b->all_button : b->ham_button) stops.push_back(b);
    const Band* here = band();
    // The nearest that way, and round from the last to the first. Two stops can share a stretch, so a band is
    // told from another by itself and not only by where it is.
    const auto on = std::find(stops.begin(), stops.end(), here);
    if (on != stops.end()) {
        const auto n = static_cast<int>(stops.size());
        const auto i = static_cast<int>(on - stops.begin()) + (by < 0 ? -1 : 1);
        return go(who, *stops[static_cast<size_t>((i + n) % n)]);
    }
    if (by < 0) {
        for (auto it = stops.rbegin(); it != stops.rend(); ++it)
            if ((*it)->to_hz <= hz()) return go(who, **it);
        return go(who, *stops.back());
    }
    for (const Band* b : stops)
        if (b->from_hz > hz()) return go(who, *b);
    go(who, *stops.front());
}

void Tuning::go_to_band(Who who, const std::string& name) {
    const Band* found = nullptr;
    // Two have the name 15m and two 60m: the ham one, unless the other is asked for by its whole name.
    for (const Band* b : all_bands())
        if (b->key() == name || (b->name == name && !found)) found = b;
    if (!found) throw Refused("There is no band called " + name + ".");
    go(who, *found);
}

void Tuning::use_vfo(Who who, int vfo) {
    if (who == Who::borrower) {
        const Spot& s = place.vfos[static_cast<size_t>(vfo)];
        over_.vfo = vfo;
        over_.hz = s.hz;
        over_.mode = s.mode;
    } else {
        if (vfo != this->vfo()) rit_hz_ = 0;
        leave(place.vfos[static_cast<size_t>(place.vfo)]);
        over_.vfo.reset();
        over_.hz.reset();
        place.vfo = vfo;
    }
    usual_.moved(hz(), region);
}

void Tuning::copy_vfo() {
    remember_without_wr12(1 - at(), hz());
    place.vfos[1 - at()] = {hz(), mode()};
}

void Tuning::set_filter(Who who, const Filter& f) {
    if (who == Who::borrower) {
        over_.filter = f;
        over_.filter_group = group();
        return;
    }
    if (over_.filter_group == group()) over_.filter.reset();
    place.filters[group()] = f;
}

void Tuning::set_preset(Who who, int preset) {
    if (preset < 1 || preset > 3) throw Refused("There are three filter presets, 1 to 3.");
    set_filter(who, {preset, {}});
}

void Tuning::set_edges(Who who, Edges edges) {
    if (edges.low_hz >= edges.high_hz) throw Refused("The filter's low edge must be under its high edge.");
    set_filter(who, filter_by_hand(edges, group()));
}

// ---- Borrowing

void Tuning::lend(std::optional<int> vfo) {
    over_ = {};
    if (vfo) over_.vfo = vfo;
    usual_.moved(hz(), region);
}

void Tuning::give_back(bool stay) {
    if (stay && over_.hz) {
        const Spot there{hz(), mode()};
        // On the person's own VFO, wherever the borrower was.
        Spot& own = place.vfos[static_cast<size_t>(place.vfo)];
        if (band_at(own.hz, region) != band_at(there.hz, region)) leave(own);
        remember_without_wr12(static_cast<size_t>(place.vfo), there.hz);
        own = there;
        rit_hz_ = 0;
    } else if (stay && over_.mode) {
        place.vfos[at()].mode = *over_.mode;
    }
    over_ = {};
    usual_.moved(hz(), region);
}

// ---- The WR12

// Before the VFO goes to hz.
void Tuning::remember_without_wr12(size_t vfo, int64_t hz) {
    std::optional<Spot>& before = place.without_wr12[vfo];
    if (!on_wr12(hz))
        before.reset();
    else if (!before)
        before = place.vfos[vfo];
}

void Tuning::leave_wr12() {
    if (over_.hz && on_wr12(*over_.hz)) {
        over_.hz.reset();
        over_.mode.reset();
    }
    for (size_t i = 0; i < 2; ++i) {
        Spot& own = place.vfos[i];
        if (!on_wr12(own.hz)) continue;
        leave(own);
        own = std::exchange(place.without_wr12[i], {}).value_or(Spot{});
    }
    rit_hz_ = 0;
    usual_.moved(hz(), region);
}
}  // namespace ox::radio
