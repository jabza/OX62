#include "around.hpp"

#include <cmath>

#include "common/bands.hpp"
#include "moment.hpp"
#include "words.hpp"

namespace ox {
static StatusLook status_of(const Services& services, const Known& known, bool keyboard) {
    const auto& radio = known.radio;
    const std::string bluetooth = known.bluetooth.get("state", "");
    bool music = false;
    if (known.bluetooth["devices"].is_array())
        for (const auto& device : known.bluetooth["devices"]) {
            if (!field(device, "connected", false)) continue;
            music |= field(device, "kind", "") == "headphones";
            keyboard |= field(device, "kind", "") == "keyboard";
        }
    StatusLook look;
    // Until Radio is there, the first two say what will be in their place.
    const bool there = radio["mode"].is_string();
    look.tags = {{{there ? "VFO-" + radio.get("vfo", "A") : tr("VFO"), there},
                  {there ? mode_words(radio.get("mode", "")) : tr("MODE"), there},
                  {capitals(tr(services.setting("radio.agc", "auto"))),
                   services.setting("radio.agc", "auto") != "off"},
                  {tr("PRE"), services.setting("radio.pre", false)},
                  {tr("ATT"), services.setting("radio.att", false)},
                  {tr("ATU"), services.setting("radio.atu", false)}}};
    look.cable = known.network.get("internet", "") == "cable";
    look.icons = {look.cable || known.network.get("state", "") == "joined",
                  bluetooth == "on" || bluetooth == "connected",
                  music,
                  keyboard,
                  known.gps.get("state", "") == "found",
                  known.mcp.get("connected", false)};
    return look;
}

// "S7", "S9+20", or "-104.7".
static std::string strength(double dbm, bool in_dbm) {
    if (in_dbm) return number(dbm, 1);
    const int units = int(std::floor((dbm + 127) / 6 + .5));
    if (units <= 9) return "S" + std::to_string(std::max(units, 0));
    const int over = int(std::lround((dbm + 73) / 10)) * 10;
    return over > 0 ? "S9+" + std::to_string(over) : "S9";
}

static SignalLook signal_of(const Services& services, const Known& known,
                            const std::optional<Strength>& past) {
    using enum SignalLook::Style;
    SignalLook look;
    if (known.sending()) {
        look.style = sending;
        look.watts = std::lround(std::clamp(known.meter.get("watts", 0.), 0., 99.) * 10) / 10.;
        look.swr = std::lround(std::clamp(known.meter.get("swr", 1.), 1., 99.) * 10) / 10.;
        return look;
    }
    look.style = services.setting("display.meter_style", "bars") == "needle" ? needle : bars;
    // A chip that doesn't answer has no signal: an old one would be a lie.
    if (!known.chip.get("answering", true)) return look;
    const Strength now = past.value_or(strength_of(known.meter));
    if (!std::isfinite(now.dbm)) return look;
    const double dbm = std::clamp(now.dbm, -200., 100.);
    look.value = strength(dbm, services.setting("display.meter_unit", "s") == "dbm");
    look.now = signal_place(dbm);
    if (services.setting("display.meter_peak", true)) look.peak = signal_place(now.peak_dbm);
    return look;
}

std::string time_text(std::time_t utc, int offset_s, bool twelve_hours) {
    const auto minutes = ((utc + offset_s) % 86400 + 86400) % 86400 / 60;
    auto hours = int(minutes / 60);
    if (twelve_hours) hours = (hours + 11) % 12 + 1;
    char text[16];
    snprintf(text, sizeof text, "%02d:%02d", hours, int(minutes % 60));
    return text;
}

static ClockLook clock_of(const Services& services, const Known& known) {
    using enum ClockLook::Power;
    ClockLook look;
    const auto& power = known.power;
    const bool volts = services.setting("display.battery", "percent") == "volts";
    look.full = power.get("percent", 0);
    if (power[volts ? "volts" : "percent"].is_number())
        look.battery = volts ? number(power.get("volts", 0.), 1) + " V" : std::to_string(look.full) + "%";
    const int left = std::min(power.get("minutes_left", -1), 99 * 60 + 59);
    if (left >= 0 && services.setting("display.battery_time", true)) {
        char text[24];
        snprintf(text, sizeof text, " ~%dh%02d", left / 60, left % 60);
        look.battery += text;
    }
    look.power = !power.get("steady", false)                   ? not_sure_yet
                 : power.get("plugged_in", false)              ? plugged_in
                 : look.full <= 20 || (left >= 0 && left < 30) ? low
                                                               : good;
    if (known.clock["set_by"].is_null()) {
        look.time = "--:--";
        return look;
    }
    const std::time_t now = utc_now();
    look.time = time_text(now, known.clock.get("offset_s", 0), services.setting("clock.hours", 24) == 12);
    if (services.setting("display.clock_seconds", true)) {
        char text[8];
        snprintf(text, sizeof text, ":%02d", int(now % 60));
        look.seconds = text;
    }
    return look;
}

static BarLook bar_of(const Services& services, const Known& known) {
    using Small = BarLook::Small;
    const auto& radio = known.radio;
    BarLook look;
    const json& sending = radio["sending"];
    const std::string sender = field(sending, "name", "");
    if (sending.is_object() && !sender.empty()) {
        look.left = BarLook::Left::sending;
        look.name = tr("Sending from {1}", {sender});
    } else {
        const std::string station = services.setting("display.mark_names", true) ? known.name_here() : "";
        if (!station.empty()) {
            look.left = BarLook::Left::station;
            look.name = station;
            look.detail = known.here.get("detail", "");
        } else {
            look.left = BarLook::Left::band;
            look.name = band_title(radio.get("hz", int64_t(0)), known.region());
        }
        const json& control = radio["control"];
        if (field(control, "who", "") == "web" && !field(control, "name", "").empty())
            look.detail = tr("{1} is in control", {field(control, "name", "")});
    }
    if (radio["hz"].is_number()) look.dial = dial(radio.get("hz", 0.));
    look.step_digit = digit_of(radio.get("step_hz", 0.));
    look.locked = radio.get("locked", false);
    look.mode = mode_words(radio.get("mode", ""));
    look.call = services.setting("me.call", "");
    look.grid = services.setting("me.grid", "");
    const auto tag = [&](const std::string& text, bool on) {
        look.small.push_back({text, on ? Small::Is::on : Small::Is::off});
    };
    tag(tr("DNF"), services.setting("radio.notch", false));
    tag(tr("NB"), services.setting("radio.nb", false));
    tag(tr("NR"), services.setting("radio.nr", false));
    // Never more than there is room for: what is only for sending goes when nothing can be sent, and what is
    // only for listening goes while sending.
    const std::string mode = radio.get("mode", "");
    const bool on_air = known.sending(), rx_only = services.setting("transmit.rx_only", false),
               trainer = (mode == "cw" || mode == "cw-r") && services.setting("morse.trainer", false),
               can_send = on_air || (!rx_only && !trainer);
    if (can_send && radio.get("xit_hz", 0)) tag(tr("XIT"), true);
    if (!on_air && radio.get("rit_hz", 0)) tag(tr("RIT"), true);
    if (can_send && radio.get("split", false)) tag(tr("SPL"), true);
    if (radio.get("wr12", false)) tag(tr("WR12"), true);
    if (on_air)
        look.small.push_back({tr("TX"), Small::Is::red});
    else if (trainer)
        look.small.push_back({tr("TRAINER"), Small::Is::warning});
    else if (rx_only)
        look.small.push_back({tr("RX"), Small::Is::red});
    if (known.sound["recording"].is_object()) look.small.push_back({"", Small::Is::recording});
    return look;
}

constexpr uint32_t lit_ms = 1000, going_out_ms = 300;  // after the last tone, so it doesn't flicker

BarLook::Morse Around::morse_of(const Services& services, const Known& known) {
    BarLook::Morse look;
    const std::string mode = known.radio.get("mode", "");
    const auto& reading = known.reading;
    if ((mode != "cw" && mode != "cw-r") || !reading.known()) return tone_ = -1, look;
    if (known.sending()) {
        look.wpm = services.setting("morse.wpm", 18);
        tone_ = -1;
    } else if (reading.get("live", false)) {
        look.wpm = std::clamp(reading.get("wpm", 0), 0, 99);
    }
    look.bars = reading.get("on", false);
    if (look.bars && !known.sending() && reading["off_hz"].is_number()) {
        // Where the station is on the spectrum. With this firmware the tone rises as the dial goes up, in CW
        // and CW-R alike, so one that's too high is to the left.
        const double off = std::clamp(reading.get("off_hz", 0.), -1000., 1000.);
        tone_ = 7 - std::clamp(int(std::lround(off / 10)), -7, 7);
        tone_ms_ = now_ms();
    }
    const uint32_t passed = now_ms() - tone_ms_;
    if (!look.bars || passed >= lit_ms + going_out_ms) tone_ = -1;
    look.lit = tone_;
    if (tone_ >= 0 && passed > lit_ms) look.light = 100 - int((passed - lit_ms) * 100 / going_out_ms);
    return look;
}

static lv_obj_t* group(lv_obj_t* parent) {
    auto* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_size(object, 800, 480);
    return object;
}

Around::Around(lv_obj_t* parent)
    : top_(group(parent)),
      middle_(group(parent)),
      status_(top_, {2, 2, 360, 62}, draw_status),
      signal_(top_),
      clock_(top_),
      bar_(middle_),
      buttons_{{{parent, button_box(0), draw_button},
                {parent, button_box(1), draw_button},
                {parent, button_box(2), draw_button},
                {parent, button_box(3), draw_button},
                {parent, button_box(4), draw_button}}} {}

void Around::show(const Services& services, const Known& known, bool keyboard, const Buttons& buttons,
                  int pressed, Screen::Around which, const std::optional<Strength>& past) {
    lv_obj_set_hidden(top_, which == Screen::Around::nothing);
    lv_obj_set_hidden(middle_, which != Screen::Around::all);
    status_.show(status_of(services, known, keyboard));
    clock_.show(clock_of(services, known));
    BarLook bar = bar_of(services, known);
    bar.morse = morse_of(services, known);
    bar_.show(std::move(bar));
    show_meter(services, known, past);
    for (size_t i = 0; i < buttons.size(); ++i) {
        ButtonLook look = buttons[i];
        look.pressed = int(i) == pressed;
        buttons_[i].show(std::move(look));
    }
}

void Around::show_meter(const Services& services, const Known& known, const std::optional<Strength>& past) {
    signal_.show(signal_of(services, known, past));
}
}  // namespace ox
