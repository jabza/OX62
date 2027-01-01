#include "radio.hpp"

#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <thread>

#include "chip/mic_keys.hpp"
#include "common/geo.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

namespace ox {
using namespace std::chrono_literals;

namespace {
constexpr Millis longest_wait_for_settings{3000};
constexpr auto chip_is_silent = 3s;
constexpr auto old_news = 150ms;  // until its packets are about what we last told it
constexpr auto button_held = 1s;
constexpr auto countdown = 30s;
// A transmission pulls the battery down and may end before that matters.
constexpr auto wait_for_its_end = 15s;
constexpr uint32_t ring_lines = 64;
constexpr auto over_after = 1s;  // Morse has its rests
// System has the radio switched off long before this, whatever hangs. So then it's System that does.
constexpr Millis off_by_itself{20'000}, ask_again{2000};

double wall_clock() {
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}
}  // namespace

std::string Radio::calibration_file() {
    return paths::run("radio/calibration");
}

Radio::Radio(Bus& bus, const std::string& chip_path, const std::string& stream_path)
    : service_(bus, "Radio"),
      settings_(bus),
      settings_service_(bus, "Settings"),
      system_(bus, "System"),
      pins_(chip_path),
      link_(service_.loop(), chip_path, stream_path, pins_,
            {[this](const chip::Link::Status& s) { chip_changed(s); },
             [this](const chip::Packet& p) { packet(p); }, [this] { tell_about_the_chip(); }},
            calibration_file()),
      sending_(service_, *this, link_, pins_) {
    // If the one before us died with the key down, the radio is still sending.
    pins_.key_up();
    offer_look();
    offer_tuning();
    offer_borrowing();
    offer_the_rest();
    try {
        ring_ = std::make_unique<RingWriter>(paths::run("spectrum"), chip::spectrum_points, ring_lines);
    } catch (const std::exception& e) {
        log_error(std::string("There will be no spectrum: ") + e.what());
    }

    settings_.on("", [this](const std::string& name, const json& value) {
        options_.values[name] = value;
        if (name == "me.grid" && value.is_string()) {
            const auto here = grid_position(value.get<std::string>());
            tuning_.region = here ? itu_region(*here) : 1;
        }
        // What a person changes while an app has the radio is the person's from then on.
        if (began_) options_.over.erase(name);
        if (apply_waiting_) return;
        apply_waiting_ = true;
        loop().post([this] {
            apply_waiting_ = false;
            apply();
        });
    });
    watches_.push_back(bus.on_presence("org.ox62.Settings", [this](bool there) {
        if (there)
            settings_service_.look("place", json::object(), [this](const Answer& a) {
                if (a.ok) take_place(a.value);
            });
    }));
    watches_.push_back(bus.on_presence("org.ox62.Usb", [this](bool there) {
        usb_there_ = there;
        if (!updating_) pins_.usb_serial(there);  // or the updater couldn't use the pins
    }));
    system_.follow("versions", [this](const json& v) {
        const json chip = v.is_object() ? v.value("radio_firmware", json()) : json();
        no_firmware_ = chip.is_object() && chip.value("unfinished", false);
        link_.may_reset(!no_firmware_);
        tell_about_the_chip();
    });
    // Posted, because each of the settings comes in just after this.
    settings_.when_ready([this] {
        loop().post([this] {
            settings_known_ = true;
            if (place_known_) begin();
        });
    });
    loop().after(longest_wait_for_settings, [this] {
        if (!began_) log_error("Settings doesn't answer, so the radio starts receiving only");
        begin();
    });
    link_.start();
}

// ---- Beginning

void Radio::take_place(const json& place) {
    // Settings can come back after a restart of its own. Then ours is newer.
    const bool untouched = tuning_.place == radio::Place{} || !began_;
    if (!place_known_ && untouched) {
        const auto factory = tuning_.place.chip_bands;
        tuning_.place = radio::place_from(place);
        if (factory) tuning_.place.chip_bands = factory;
        to_save_ = radio::place_from(place);
    }
    place_known_ = true;
    if (began_) {
        // When it crashed, the last second may not have been on the card yet.
        if (place != radio::to_json(tuning_.place)) save_place();
        apply();
    } else if (settings_known_) {
        begin();
    }
}

void Radio::begin() {
    if (began_) return;
    began_ = true;
    tuning_.lend({});  // so that the mode it was left in stays until the dial crosses into another part
    tuning_.give_back(false);
    apply();
    service_.start();
}

void Radio::save_place() {
    // Before we know what it was, what we have would write over it.
    if (place_known_) settings_service_.change("place", radio::to_json(tuning_.place));
}

// ---- News from the chip

bool Radio::hears_the_chip() const {
    return chip_.up && Clock::now() - last_packet_ < chip_is_silent;
}

void Radio::chip_changed(const chip::Link::Status& status) {
    const bool came_up = status.up && !chip_.up;
    chip_ = status;
    if (came_up && status.block && chip::looks_right(*status.block)) {
        const auto bands = chip::table_of(*status.block).on;
        // All shut is our own RX only from before, and not how Xiegu made it.
        if (bands != chip::BandSwitches{}) tuning_.place.chip_bands = bands;
    }
    if (came_up) apply();
    sending_.chip_says(status);
    tell_about_the_chip();
}

void Radio::tell_about_the_chip() {
    tell("chip", chip_state(), told_chip_);
    tell("state", state(), told_state_);
}

void Radio::packet(const chip::Packet& p) {
    const auto now = Clock::now();
    const bool was_sending = last_ && last_->sending, was_silent = !hears_the_chip();
    last_packet_ = now;
    last_ = p;
    if (!began_) return;
    if (cut_off_ && !p.sending) {
        cut_off_ = no_antenna_ = false;
        apply();
    }
    if (p.sending) last_sent_ = now;
    if (relays_wait_ && relays_may_move()) apply();
    sending_.packet(p);
    // At first the chip can still send what a Radio that crashed left on it.
    if (!in_charge_since_ && link_.written()) in_charge_since_ = now;
    const bool in_charge = in_charge_since_ && now - *in_charge_since_ > old_news;
    if (const bool by_itself = in_charge && p.sending && !sending_.ours(); by_itself != keyed_by_itself_) {
        keyed_by_itself_ = by_itself;
        keyed_by_the_chip(by_itself);
    }

    follow_antenna(p, now);
    follow_warnings(p, now);
    write_down(p, now);
    follow_keys(p, now);
    follow_battery(p, now);
    follow_picture(p, now);
    if (p.sending != was_sending || was_silent || tone_only_) tell_about_the_chip();
}

// The hand microphone, VOX and the KEY jack go to the chip without asking us.
void Radio::keyed_by_the_chip(bool sending) {
    chip_keyed_since_.reset();
    if (!sending) return;
    // A key that only sounds its tone puts nothing on the air.
    if (!tone_only_) chip_keyed_since_ = std::round(wall_clock() * 10) / 10;
    touched(false);
}

void Radio::follow_antenna(const chip::Packet& p, Clock::time_point now) {
    // The tuner looks for a match, and one watt can't hurt.
    const bool protect =
        p.sending && !sending_.tuning_atu() && !(sending_.antenna_check() && set_watts_ <= 1);
    if (!guard_.reading(now, protect, p.watts, p.swr, set_watts_)) return;
    if (guard_.hopeless()) {
        log_warning("The antenna doesn't match at all, so the transmission ended");
        // The hand microphone and the key can't be let go of, but without power they send nothing.
        no_antenna_ = cut_off_ = !sending_.active();
        sending_.stop("The antenna doesn't match, so the radio stopped. Is it connected?");
    } else if (guard_.most()) {
        log_warning("The antenna doesn't match, so the power went down");
    }
    apply();
}

void Radio::follow_warnings(const chip::Packet& p, Clock::time_point now) {
    // Between two dots the chip says that it sends 0 W.
    if (!keyed_by_itself_ || !in_morse() || p.watts <= 0)
        key_down_since_.reset();
    else if (!key_down_since_)
        key_down_since_ = now;
    const char* w = warning();
    if (w == told_warning_) return;
    const bool heat = p.too_hot || told_warning_ == hot;
    told_warning_ = w;
    if (heat) apply();  // with less power, or with all of it again
    tell_about_the_chip();
}

// One line for each transmission, so that a report shows what the radio did. Never what was said or keyed.
void Radio::write_down(const chip::Packet& p, Clock::time_point now) {
    if (p.sending && !tone_only_ && in_charge_since_) {
        if (!log_) log_ = OnTheAir{sending_.log_words(), on_the_dial().hz, 0, 0, now, now};
        log_->watts = std::max(log_->watts, p.watts);
        log_->swr = std::max(log_->swr, p.swr);
        log_->last = now;
    } else if (log_ && now - log_->last > over_after) {
        const auto s = std::chrono::duration<double>(log_->last - log_->since).count();
        char line[200];
        std::snprintf(line, sizeof line, "Sent by %s: %.4f MHz, %.1f W, SWR %.1f, %.1f s", log_->who.c_str(),
                      double(log_->hz) / 1e6, log_->watts, log_->swr, s);
        log_info(line);
        log_.reset();
    }
}

void Radio::follow_keys(const chip::Packet& p, Clock::time_point now) {
    if (p.mic_key != mic_key_) {
        const std::string before = chip::mic_key(mic_key_).name;
        const auto [key, band] = chip::mic_key(p.mic_key);
        mic_key_ = p.mic_key;
        if (!before.empty()) service_.changed("mic_key", {{"key", before}, {"band", ""}, {"down", false}});
        if (!key.empty()) {
            touched(true);
            service_.changed("mic_key", {{"key", key}, {"band", band}, {"down", true}});
        }
    }
    if (!p.power_button) {
        button_since_.reset();
    } else if (!button_since_) {
        button_since_ = now;
    } else if (now - *button_since_ >= button_held) {
        button_since_ = now;
        switch_off();
    }
}

void Radio::follow_battery(const chip::Packet& p, Clock::time_point now) {
    const bool before = battery_.runs_on_it();
    const bool was_warm = battery_.state().too_warm;
    battery_.reading(p, options_.get("system.charging", true), now);
    if (battery_.runs_on_it() != before || battery_.state().too_warm != was_warm) apply();
    if (!battery_.empty()) {
        empty_since_.reset();
        off_at_.reset();
    } else {
        if (!empty_since_) empty_since_ = now;
        if (!off_at_ && (!p.sending || now - *empty_since_ > wait_for_its_end)) off_at_ = now + countdown;
        if (off_at_ && now >= *off_at_) switch_off();
    }
    tell("power", power_state(), told_power_);
}

// The chip only asks: it is System that stops everything, and the power goes when Linux is down.
void Radio::switch_off() {
    if (switching_off_) return;
    switching_off_ = true;
    sending_.stop("The radio is switching off.");
    save_place();
    // Whatever hangs, somebody who switches the radio off finds it off.
    still_on_ = loop().after(off_by_itself, [this] {
        log_error("Linux didn't switch off, so the chip cuts the power");
        std::thread(::sync).detach();  // which can hang as well
        still_on_ = loop().after(Millis(500), [this] {
            link_.cut_the_power();
            switching_off_ = false;
            apply();
        });
    });
    ask_to_switch_off();
    apply();
}

void Radio::ask_to_switch_off() {
    system_.change("switch_off", json::object(), [this](const Answer& a) {
        if (a.ok || !switching_off_) return;
        // Nobody there: it may just be starting again.
        if (!a.refused) return void(loop().after(ask_again, [this] { ask_to_switch_off(); }));
        // Not while the chip's firmware is being written, for one.
        loop().cancel(still_on_);
        switching_off_ = false;
        apply();
    });
}

void Radio::start_the_chip_again() {
    sending_.stop("The radio chip didn't stop sending, so it was started again.");
    save_place();  // the power can go with it
    link_.restart_chip();
}

void Radio::follow_picture(const chip::Packet& p, Clock::time_point now) {
    if (link_.written() >= next_view_number_) ++packets_since_;
    if (packets_since_ > 2) view_ = next_view_;  // the first two can still be the old ones

    if (ring_) {
        const auto time = std::chrono::system_clock::now().time_since_epoch();
        const auto picture = radio::picture(p, view_.dial_hz, view_.zoom, p.sending ? 0 : view_.add_db);
        ring_->write(std::chrono::duration_cast<std::chrono::microseconds>(time).count(), picture.centre_hz,
                     picture.span_hz, p.sending, picture.db.data());
    }

    json m{{"n", 0},
           {"hz", static_cast<int64_t>(view_.dial_hz)},
           {"dbm", nullptr},
           {"peak_dbm", nullptr},
           {"squelched", false},
           {"watts", nullptr},
           {"swr", nullptr}};
    if (p.sending) {
        meter_.moved();
        if (++packets_sending_ % 3) return;
        m["watts"] = tone_only_ ? 0 : p.watts;
        if (p.swr > 0) m["swr"] = p.swr;
    } else {
        packets_sending_ = 0;
        if (packets_since_ < 4) return;  // half of it could be from where we were before
        const auto reading = meter_.reading(p, view_.add_db, now);
        if (!reading) return;
        m["dbm"] = reading->dbm;
        m["peak_dbm"] = reading->peak_dbm;
        m["squelched"] = p.squelched || p.fm_squelched;
    }
    m["n"] = ++meter_number_;
    last_meter_ = m;
    service_.changed("meter", m);
}
}  // namespace ox
