// What the chip has to do now: all its settings, worked out from what the person set, what a borrower laid
// over it, and what is being sent.
#include <cmath>
#include <cstdlib>

#include "radio.hpp"

namespace ox {
using radio::Tuning;

namespace {
constexpr Millis relays_after{300};  // not between two dots

size_t index(int vfo) {
    return static_cast<size_t>(vfo);
}

chip::Tone tone(const radio::Options& o, const std::string& name, const std::array<const char*, 5>& at) {
    chip::Tone t;
    for (size_t i = 0; i < at.size(); ++i) t.db[i] = o.get(name + "_" + at[i] + "_db", 0);
    // With every slider in the middle it does nothing, so then it's off.
    t.on = o.get(name, true) && t.db != decltype(t.db){};
    return t;
}
}  // namespace

// ---- Where it transmits, and whether it may

Radio::Transmit Radio::transmit(int shift_hz) const {
    const radio::Spot dial{tuning_.hz(), tuning_.mode()};
    radio::Spot to = dial;
    // Split and XIT belong to the person's frequency and not to a borrower's.
    if (!tuning_.moved_by_borrower()) {
        if (options_.get("transmit.split", false)) to = tuning_.place.vfos[index(1 - tuning_.vfo())];
        to.hz += std::clamp(options_.get("transmit.xit_hz", 0), -1500, 1500);
    }
    to.hz += shift_hz;
    const int64_t away = to.hz - dial.hz;
    // This firmware ignores its own split switch. XIT reaches this far, for the hand microphone and the key
    // too.
    if (to.mode == dial.mode && std::abs(away) <= 1500)
        return {to.hz, to.mode, static_cast<int>(away), false};
    return {to.hz, to.mode, 0, true};
}

radio::Situation Radio::situation(int64_t hz, Mode mode) const {
    radio::Situation s;
    s.other_radio = radio::of_another_radio(chip_.firmware);
    s.rx_only = !began_ || options_.get("transmit.rx_only", true);
    s.anywhere = options_.get<std::string>("transmit.allowed", "ham") == "anywhere";
    s.receive_only = receive_only();
    s.trainer = options_.get("morse.trainer", false);
    s.wr12 = why_not_wr12();
    s.hz = hz;
    s.chip_hz = tuning_.chip_hz(hz);
    s.transverter = tuning_.transverter(hz).has_value();
    s.mode = mode;
    return s;
}

radio::Situation Radio::on_the_dial() const {
    const Transmit t = transmit();
    if (sending_.ours() || !t.move_dial) return situation(t.hz, t.mode);
    return situation(tuning_.hz(), tuning_.mode());
}

std::optional<std::string> Radio::why_not_send(int shift_hz) const {
    if (updating_) return "The radio's firmware is being updated.";
    if (switching_off_) return "The radio is switching off.";
    const Transmit t = transmit(shift_hz);
    if (auto why = radio::why_not(situation(t.hz, t.mode))) return why;
    if (!hears_the_chip()) return "The radio chip isn't answering.";
    if (chip_.spoiled)
        return "The radio chip's own settings are damaged, so nothing is sent. Switch the radio off and on.";
    // Its table of bands can't change until 3 seconds after a transmission.
    if (!sending_.ours() && chip_.tried != wanted_table())
        return "The radio isn't ready to send here yet. Try again in a few seconds.";
    return {};
}

double Radio::watts(const radio::Situation& s) const {
    if (cut_off_ || sending_.stuck()) return 0;
    // The talk button ends such an app, so nobody means to talk where that one is.
    if (borrow_ && borrow_->ends_on_touch && !sending_.ours()) return 0;
    radio::Power p;
    p.wanted = sending_.watts().value_or(options_.get("transmit.watts", 5.0));
    p.max = options_.get("transmit.max_watts", 8.0);
    p.digital_max = options_.get("transmit.digital_max_watts", 5.0);
    p.digital = sending_.digital() || group_of(s.mode) == Group::digital;
    if (const auto t = tuning_.transverter(s.hz)) p.transverter = t->max_watts;
    p.protection = guard_.most();
    p.on_battery = battery_.runs_on_it();
    p.hot = too_hot();
    return radio::watts(s, p);
}

// How Xiegu set the chip's own list of bands. RX only shuts them all, and the chip keeps that while only we
// restart, so what it says then isn't it.
chip::BandSwitches Radio::factory_bands() const {
    if (tuning_.place.chip_bands) return *tuning_.place.chip_bands;
    chip::BandSwitches all;
    all.fill(1);
    return all;
}

chip::BandTable Radio::wanted_table() const {
    const auto ranges = chip_.block ? chip::ranges_of(*chip_.block) : std::vector<Range>{};
    return radio::band_table(on_the_dial(), factory_bands(), ranges);
}

// ---- All the settings

chip::Settings Radio::chip_settings() const {
    chip::Settings c;
    const radio::Situation s = on_the_dial();
    receiving_settings(c);
    sending_settings(c, s);
    sound_settings(c);
    morse_settings(c, s);
    c.charging = options_.get("system.charging", true) && !battery_.state().too_warm;
    return c;
}

void Radio::receiving_settings(chip::Settings& c) const {
    for (size_t i = 0; i < 2; ++i) {
        const radio::Spot& s = tuning_.place.vfos[i];
        c.vfo[i] = {tuning_.chip_hz(s.hz), s.mode};
    }
    c.vfo_in_use = tuning_.vfo();
    c.vfo[index(tuning_.vfo())] = {tuning_.chip_hz(tuning_.hz()), tuning_.mode()};
    c.rit_hz = tuning_.rit_hz();
    if (on_wr12_if()) {
        c.vfo[index(tuning_.vfo())].hz = radio::wr12_if_hz;
        c.mirrored = true;
        c.rit_hz = -c.rit_hz;
    }

    c.pre = options_.get("radio.pre", false);
    c.att = options_.get("radio.att", false);
    c.rf_gain = options_.get("radio.rf_gain", 100);
    c.squelch = options_.get("radio.squelch", 0);
    c.span = radio::chip_span(options_.get("radio.zoom", 4));

    std::string agc = options_.get<std::string>("radio.agc", "auto");
    if (agc == "auto") {
        const Group g = tuning_.group();
        if (g == Group::voice)
            agc = options_.get<std::string>("radio.agc_auto_voice", "slow");
        else if (g == Group::morse)
            agc = options_.get<std::string>("radio.agc_auto_morse", "fast");
        else if (g == Group::digital)
            agc = options_.get<std::string>("radio.agc_auto_digital", "fast");
        else
            agc = options_.get<std::string>("radio.agc_auto_am_fm", "slow");
    }
    c.agc = agc == "off" ? 0 : agc == "fast" ? 2 : 1;
    const int hang = options_.get("radio.agc_hang", 0);
    c.agc_hang = hang > 0;
    c.agc_ms = hang > 0 ? hang : c.agc == 2 ? 100 : 1000;
    c.agc_knee_db = options_.get("radio.agc_knee_db", -60);
    c.agc_slope_db = options_.get("radio.agc_slope_db", 6);

    const radio::Edges e =
        radio::chip_edges(tuning_.edges(), tuning_.group(), options_.get("morse.tone_hz", 600));
    c.filter_low_hz = e.low_hz;
    c.filter_high_hz = e.high_hz;

    c.nr = options_.get("radio.nr", false);
    c.nr_strength = options_.get("radio.nr_strength", 20) * 60 / 100;
    c.nb = options_.get("radio.nb", false);
    c.nb_strength = options_.get("radio.nb_strength", 10);
    c.nb_width = options_.get("radio.nb_width", 10);
    if (options_.get("radio.notch", false))
        c.notch = options_.get<std::string>("radio.notch_kind", "auto") == "hand" ? 1 : 2;
    c.notch_hz = options_.get("radio.notch_hz", 1000);
    c.notch_width_hz = options_.get("radio.notch_width_hz", 50);
}

void Radio::sending_settings(chip::Settings& c, const radio::Situation& s) const {
    const Transmit t = transmit();
    c.xit_hz = t.xit_hz;
    if (t.move_dial && sending_.ours()) {
        c.vfo[index(tuning_.vfo())] = {tuning_.chip_hz(t.hz), t.mode};
        c.rit_hz = 0;
    }
    c.watts = watts(s);
    const bool allowed = !radio::why_not(s);
    // What it hears in the room can only be meant for the air when somebody there can see that it sends.
    const Group g = group_of(s.mode);
    const bool sound_of_a_person = g == Group::voice || g == Group::am || g == Group::fm;
    c.vox = allowed && sound_of_a_person && !sending_.ours() && control_.empty() &&
            options_.get("transmit.vox", false);
    c.vox_sensitivity = options_.get("transmit.vox_sensitivity", 50);
    c.vox_ignore_speaker = options_.get("transmit.vox_ignore_speaker", 50);
    c.vox_stop_ms = options_.get("transmit.vox_stop_ms", 500);
    const std::string mic = options_.get<std::string>("transmit.mic", "auto");
    c.mic = mic == "built_in" ? 0 : mic == "hand" ? 1 : 2;
    c.mic_gain = options_.get("transmit.mic_gain", 60) / 2;
    c.hand_mic_gain = options_.get("transmit.hand_mic_gain", 40) / 2;
    c.mic_tone = tone(options_, "transmit.mic_tone", {"300", "700", "1200", "1800", "2300"});
    const std::string compression = options_.get<std::string>("transmit.compression", "off");
    c.compression = compression == "low" ? 1 : compression == "medium" ? 2 : compression == "high" ? 3 : 0;
    if (chip_.block) {
        const chip::Bias b = chip::bias_of(*chip_.block);
        c.bias_driver = b.driver;
        c.bias_final = b.final;
    }

    c.atu = options_.get("radio.atu", false) && !on_wr12_if();
    // What the tuner found nearest to here, within what one match is good for.
    int64_t nearest = 3;
    for (const auto& [at, network] : tuning_.place.atu)
        if (const int64_t away = std::abs(at - s.hz / 25'000); away < nearest) {
            nearest = away;
            c.atu_network = network;
        }
}

void Radio::sound_settings(chip::Settings& c) const {
    const bool quiet = borrow_ && borrow_->quiet && speaker_ == "receiver";
    // The key's tone comes out of the same speaker, so then only the receiver is turned down.
    const bool only_the_tone = quiet && on_the_dial().tone_only();
    const bool silent = muted_ || waits_for_wr12() || speaker_ == "nothing" ||
                        !options_.get("sound.speaker", true) || (quiet && !only_the_tone);
    c.volume = silent ? 0 : options_.get("radio.volume", 30);
    if (only_the_tone) c.rf_gain = 0;
    // A volume of 0 doesn't silence the monitor.
    c.monitor = c.volume ? options_.get("sound.monitor", 0) : 0;
    c.phones = options_.get<std::string>("radio.side_socket", "headphones") == "headphones";
    c.linux_on_speaker = wire_to_speaker();
    if (speaker_ == "linux") c.mic_gain = c.hand_mic_gain = 0;
    // The way in is for Linux's sound and for the USB cable's. Ours always has the same loudness.
    c.line_in = sending_.linux_sound() ? 10 : options_.get("sound.usb_in", 10);
    c.line_out = options_.get("sound.usb_out", 10);
    c.tone = tone(options_, "sound.tone", {"300", "700", "1200", "1800", "2300"});
    c.fm_tone = tone(options_, "sound.fm_tone", {"50", "300", "1500", "5000", "12000"});
}

void Radio::morse_settings(chip::Settings& c, const radio::Situation& s) const {
    c.wpm = options_.get("morse.wpm", 18);
    c.key = options_.get<std::string>("morse.key", "paddle") == "straight" ? 0
            : options_.get("morse.swap", false)                            ? 2
                                                                           : 1;
    c.iambic_b = options_.get<std::string>("morse.iambic", "a") == "b";
    c.dash = options_.get("morse.dash", 3.0);
    c.tone_hz = options_.get("morse.tone_hz", 600);
    c.tone_volume = options_.get("morse.tone_volume", 30) * 63 / 100;
    c.break_in_ms = options_.get("morse.break_in_ms", 200);
    // Alone this isn't enough: with a straight key the chip still sends. The power is 0 as well.
    c.trainer = s.tone_only() || s.shut();
}

// Relays aren't made to switch with power on them. So whatever moves one waits until nothing is on the air:
// the preamplifier, the attenuator and the antenna tuner. The band's filters are move()'s and
// follow_the_air()'s.
bool Radio::relays_may_move() const {
    return !(last_ && last_->sending) && !sending_.pressed() && Clock::now() - last_sent_ > relays_after;
}

bool Radio::keep_relays(chip::Settings& c) {
    const Relays wanted{c.pre, c.att, c.atu, c.atu_network};
    if (relays_may_move()) relays_ = wanted;
    c.pre = relays_.pre;
    c.att = relays_.att;
    c.atu = relays_.atu;
    c.atu_network = relays_.atu_network;
    return !(relays_ == wanted);
}

void Radio::atu_found(uint32_t network) {
    // The chip remembers nothing, so we do.
    auto& found = tuning_.place.atu;
    if (found.size() >= 500) found.erase(found.begin());
    found[transmit().hz / 25'000] = network;
    if (!options_.get("radio.atu", false)) settings_.set({{"radio.atu", true}});
}

// ---- Telling the chip and everybody else

// What is on the air never goes on somewhere else because split came on, or because the app that tuned there
// ended. Tuning by hand is another matter: move() looks after that.
void Radio::follow_the_air() {
    constexpr int64_t near = 10'000;  // what XIT and Digital's shift can do
    if (sending_.active()) cut_off_ = false;
    const int64_t hz = on_the_dial().chip_hz;
    // Also the first moment of the hand microphone, whose button ends an app that was somewhere else.
    if (on_air() && on_air_at_ && on_air_at_->first == sending_.id() &&
        std::abs(hz - on_air_at_->second) > near) {
        cut_off_ = true;  // ours too: the chip may still send when its new frequency comes
        sending_.stop("The frequency changed, so the radio stopped.");
    }
    // An app that only listens, or the trainer, kept the talk button and the key off the air. The hand on
    // them doesn't know that this has just ended.
    const radio::Situation now = on_the_dial();
    const bool held_back = now.receive_only || now.tone_only();
    if (std::exchange(held_back_, held_back) && !held_back && last_ && last_->sending) cut_off_ = true;
    on_air_at_ = {sending_.id(), now.chip_hz};
}

void Radio::apply() {
    if (!began_) return;
    follow_wr12();
    judge_reset();
    sending_.judge();
    mark_practice();
    follow_the_air();
    chip::Settings c = chip_settings();
    relays_wait_ = keep_relays(c);
    const radio::Situation s = on_the_dial();
    const chip::BandTable table = wanted_table();
    const uint64_t number = link_.set(chip::to_words(c), table);
    set_watts_ = c.watts;
    if (table != chip::BandTable{} || c.watts > 0 || c.vox || !c.trainer ||
        c.vfo[index(c.vfo_in_use)].hz != radio::wr12_if_hz)
        shut_since_.reset(), surely_shut_ = false;
    else if (!shut_since_)
        shut_since_ = number;

    if (s.tone_only() && !tone_only_) tone_only_number_ = number;
    tone_only_ = s.tone_only();
    if (speaker_ == "mic" && !mic_asked_) mic_number_ = number;
    mic_asked_ = speaker_ == "mic";

    const View view{
        tuning_.on_wr12(tuning_.hz()) ? static_cast<double>(wr12_.status().hz)
                                      : static_cast<double>(tuning_.hz() + (c.vfo[index(c.vfo_in_use)].hz -
                                                                            tuning_.chip_hz(tuning_.hz()))),
        options_.get("radio.zoom", 4),
        radio::front_end_db({c.pre, c.att, battery_.runs_on_it(), c.rf_gain, c.vfo[index(c.vfo_in_use)].hz})};
    if (!(view == next_view_)) {
        next_view_ = view;
        next_view_number_ = number;
        packets_since_ = 0;
        meter_.moved();
    }

    if (tuning_.place != to_save_) {
        // Not at every click of the knob, but soon after it stops.
        to_save_ = tuning_.place;
        loop().cancel(save_timer_);
        save_timer_ = loop().after(Millis(300), [this] { save_place(); });
    }
    // Not while switching off: a person may take it out of the line before the next start, and would be
    // asked.
    const bool wr12 = tuning_.wr12 && tuning_.on_wr12(tuning_.hz()) && !switching_off_;
    wr12_.receive(wr12 ? std::optional(tuning_.hz()) : std::nullopt);
    tell("state", state(), told_state_);
}
}  // namespace ox
