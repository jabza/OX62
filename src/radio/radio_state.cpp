// What Radio says on Look.
#include <algorithm>
#include <cmath>

#include "chip/mic_keys.hpp"
#include "radio.hpp"

namespace ox {
using namespace std::chrono_literals;

namespace {
constexpr auto key_is_stuck = 10s;

const char* letter(int vfo) {
    return vfo ? "B" : "A";
}
json in_band(const Band* b) {
    return b ? b->name : "";
}
}  // namespace

void Radio::tell(const char* what, const json& now, json& before) {
    if (now == before) return;
    before = now;
    service_.changed(what, now);
}

// What a person has to know or do now, the most urgent first, or null.
const char* Radio::warning() const {
    if (!last_ || !hears_the_chip()) return nullptr;
    const bool shut = chip_.table == wanted_table() && !chip_.spoiled;
    // Its own list of bands is what stops the talk button. Without that it still sends, at 0 W, which isn't
    // quite nothing.
    if (on_the_dial().rx_only && began_ && chip_.tried == wanted_table() && !shut)
        return "Unplug the hand microphone and the Morse key. The radio chip didn't take RX only, so they "
               "can "
               "still send a little.";
    if (no_antenna_) return "The antenna doesn't match, so nothing is sent. Let go and check it.";
    if (key_down_since_ && Clock::now() - *key_down_since_ >= key_is_stuck)
        return "The Morse key is held down. Check its plug.";
    if (heat_.hot()) return "The radio is hot. Let it rest.";
    if (last_->battery_too_hot) return "The battery is too hot.";
    if (last_->battery_too_cold) return "The battery is too cold.";
    if (last_->supply_too_low) return "The power supply is too low.";
    return nullptr;
}

json Radio::state() const {
    const int64_t hz = tuning_.hz();
    const Part* part = part_at(hz, tuning_.region);
    const radio::Edges edges = tuning_.edges();
    json vfos;
    for (int i = 0; i < 2; ++i) {
        const radio::Spot& s = tuning_.place.vfos[static_cast<size_t>(i)];
        vfos[letter(i)] = {{"hz", s.hz}, {"mode", mode_name(s.mode)}};
    }
    vfos[letter(tuning_.vfo())] = {{"hz", hz}, {"mode", mode_name(tuning_.mode())}};
    const Transmit t = transmit();
    const auto why = why_not_send(sending_.shift_hz());
    json j{{"vfo", letter(tuning_.vfo())},
           {"vfos", vfos},
           {"hz", hz},
           {"mode", mode_name(tuning_.mode())},
           {"band", in_band(tuning_.band())},
           {"bands_part", part ? use_name(part->use) : ""},
           {"step_hz", tuning_.step_hz()},
           {"low_hz", edges.low_hz},
           {"high_hz", edges.high_hz},
           {"preset", tuning_.preset()},
           {"rit_hz", tuning_.rit_hz()},
           {"xit_hz", options_.get("transmit.xit_hz", 0)},
           {"split", options_.get("transmit.split", false)},
           {"wr12", tuning_.on_wr12(hz)},
           {"send_hz", t.hz},
           {"mic_on_dial", t.move_dial},
           {"locked", locked_},
           {"muted", muted_},
           {"span_hz", 384'000 / std::clamp(options_.get("radio.zoom", 4), 1, 32)},
           {"can_send", nullptr},
           {"sending", sending_.state()},
           {"on_air", last_ && last_->sending && !tone_only_},
           {"tone_only", tone_only_ && link_.written() >= tone_only_number_},
           {"lowered", guard_.most().has_value()},
           {"borrowed", nullptr},
           {"control", {{"who", control_.empty() ? "radio" : "web"}, {"name", control_}}},
           {"speaker", speaker_},
           {"hears_mic", speaker_ == "mic" && link_.written() >= mic_number_},
           {"warning", nullptr}};
    if (const char* w = warning()) j["warning"] = w;
    if (why) j["can_send"] = *why;
    if (j["sending"].is_null() && chip_keyed_since_)
        j["sending"] = {{"id", nullptr},
                        {"why", in_morse() ? "morse" : "talk"},
                        {"by", "radio"},
                        {"name", nullptr},
                        {"since", *chip_keyed_since_}};
    if (borrow_) {
        std::string by = borrow_->caller.user;
        if (by.starts_with("ox62-")) by.erase(0, 5);
        j["borrowed"] = {{"by", by}, {"why", borrow_->why}};
    }
    return j;
}

json Radio::power_state() const {
    const radio::Battery::State& b = battery_.state();
    json j{
        {"percent", nullptr},           {"volts", b.volts},       {"plugged_in", b.plugged_in},
        {"charging", b.charging},       {"too_warm", b.too_warm},  // so it isn't charged now
        {"minutes_left", nullptr},      {"steady", b.steady},     {"weak_charger", battery_.weak_charger()},
        {"switching_off_in_s", nullptr}};
    if (b.percent) j["percent"] = *b.percent;
    if (b.minutes_left) j["minutes_left"] = *b.minutes_left;
    if (switching_off_)
        j["switching_off_in_s"] = 0;
    else if (off_at_)
        j["switching_off_in_s"] =
            std::max<int64_t>(0, std::chrono::ceil<std::chrono::seconds>(*off_at_ - Clock::now()).count());
    return j;
}

json Radio::chip_state() const {
    return {{"firmware", chip_.firmware},
            {"expected", chip_.firmware == "1.0.8"},
            {"answering", hears_the_chip()},
            // Whoever sees this says to switch off and on again, and that's wrong without its firmware.
            {"gone", chip_.gone && !no_firmware_},
            {"unfinished", no_firmware_},
            {"updating", updating_}};
}

json Radio::all_bands() const {
    json list = json::array(), parts = json::array(), ham = json::array(), tunes = json::array();
    for (const Band* b : tuning_.all_bands())
        list.push_back({{"name", b->name},
                        {"key", b->key()},
                        {"from_hz", b->from_hz},
                        {"to_hz", b->to_hz},
                        {"kind", b->kind == Use::phone ? "ham" : use_name(b->kind)},
                        {"ham_button", b->ham_button},
                        {"all_button", b->all_button}});
    for (const Range& r : tuning_.ranges()) tunes.push_back({{"from_hz", r.from_hz}, {"to_hz", r.to_hz}});
    for (const Part& p : ham_plan(tuning_.region))
        parts.push_back({{"from_hz", p.from_hz}, {"to_hz", p.to_hz}, {"use", use_name(p.use)}});
    for (const Range& r : ham_ranges()) ham.push_back({{"from_hz", r.from_hz}, {"to_hz", r.to_hz}});
    return {{"bands", list}, {"parts", parts}, {"may_send", ham}, {"tunes", tunes}};
}

void Radio::offer_look() {
    const auto add = [this](const char* what, std::function<json()> fn) {
        service_.look(what, [fn](const json&, const Caller&) { return fn(); });
    };
    add("state", [this] { return state(); });
    add("power", [this] { return power_state(); });
    add("chip", [this] { return chip_state(); });
    add("meter", [this] { return last_meter_; });
    add("bands", [this] { return all_bands(); });
    add("power_button", [this]() -> json { return {{"presses", button_presses_}}; });
    add("wr12", [this] { return wr12_state(); });
    add("mic_key", [this]() -> json {
        const auto [key, band] = chip::mic_key(mic_key_);
        return {{"key", key}, {"band", band}, {"down", !key.empty()}};
    });
}
}  // namespace ox
