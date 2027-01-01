#include "hand_mic.hpp"

#include <algorithm>
#include <map>
#include <vector>

#include "display.hpp"
#include "screens/message.hpp"

namespace ox {
HandMic::HandMic(Display& display)
    : display_(display),
      key_(display.services, "Radio", "mic_key", [this] { heard(); }),
      memories_(display.services, display.known) {}

void HandMic::heard() {
    static const std::map<std::string, Key> keys = {{"f1", Key::mic_f1},           {"f2", Key::mic_f2},
                                                    {"f3", Key::mic_f3},           {"up", Key::mic_up},
                                                    {"down", Key::mic_down},       {"band_up", Key::band_up},
                                                    {"band_down", Key::band_down}, {"a_b", Key::ab},
                                                    {"tuner", Key::atu},           {"ce", Key::erase},
                                                    {"f_inp", Key::mic_input},     {"mode", Key::mic_mode},
                                                    {"vm", Key::mic_memories}};
    const std::string now = key_.get("down", false) ? key_.get("key", "") : "";
    if (now == down_) return;
    const std::string before = std::exchange(down_, now);
    if (const auto it = keys.find(before); it != keys.end()) display_.hands().key(it->second, false);
    if (now.empty()) return;
    if (const auto it = keys.find(now); it != keys.end()) return display_.hands().key(it->second, true);
    if (now == "volume_up" || now == "volume_down")
        return display_.hands().turn(Knob::volume, now == "volume_up" ? 2 : -2);
    if (now == "dot" || now.size() == 1)
        display_.hands().type(now == "dot" ? U'.' : char32_t(uint8_t(now[0])));
}

void HandMic::not_typed() {
    if (const std::string band = key_.get("band", ""); !band.empty())
        display_.services.listen("Radio", "band", {{"name", band}});
}

// Its three keys with a job of the person's choice.
struct Choice {
    Key key;
    const char *setting, *start, *held;
};
constexpr Choice choices[] = {{Key::mic_f1, "mic.f1", "pre", "mic.f1_held"},
                              {Key::mic_f2, "mic.f2", "nr", "mic.f2_held"},
                              {Key::mic_f3, "mic.f3", "filter", "mic.f3_held"}};

bool HandMic::has_hold(Key key) const {
    for (const Choice& one : choices)
        if (key == one.key) return display_.services.setting(one.held, "none") != "none";
    return false;
}

bool HandMic::press(const Press& press) {
    if (press.key == Key::mic_up || press.key == Key::mic_down)
        return step(press.key == Key::mic_up ? 1 : -1), true;
    if (press.key == Key::mic_mode) return next_mode(), true;
    if (press.key == Key::mic_memories) return display_.open_app("memories");
    const auto& services = display_.services;
    for (const Choice& one : choices) {
        if (press.key != one.key) continue;
        const bool held = press.how == How::hold;
        do_job(held ? services.setting(one.held, "none") : services.setting(one.setting, one.start), press);
        return true;
    }
    return false;
}

void HandMic::do_job(const std::string& job, const Press& press) {
    auto& services = display_.services;
    const auto& radio = display_.known.radio;
    if (job == "pre" || job == "att" || job == "nr" || job == "nb" || job == "notch")
        services.set("radio." + job, !services.setting("radio." + job, false));
    else if (job == "agc")
        services.set("radio.agc", next_agc(services.setting("radio.agc", "auto")));
    else if (job == "filter")
        services.listen("Radio", "filter", {{"preset", radio.get("preset", 0) % 3 + 1}});
    else if (job == "vfo")
        services.listen("Radio", "vfo", {{"use", "other"}});
    else if (job == "mute")
        services.listen("Radio", "mute", {{"on", !radio.get("muted", false)}});
    else if (job == "record")
        services.listen("Sound", display_.known.sound["recording"].is_object() ? "record_stop" : "record");
    else if (job == "cq")
        services.send(press, "Sound", "message_send", {{"n", 1}},
                      [this](const json&) { called_anyone(display_); });
}

// Wide FM is only for FM radio's own band, where the AM button has it.
void HandMic::next_mode() {
    static const std::vector<std::string> modes = {"lsb", "usb", "cw", "cw-r", "am", "sam", "fm"};
    std::string mode = display_.known.radio.get("mode", "");
    if (mode.ends_with("-d")) mode.resize(3);
    const auto now = std::ranges::find(modes, mode);
    const bool last = now == modes.end() || now + 1 == modes.end();
    display_.services.listen("Radio", "mode", {{"mode", last ? modes.front() : now[1]}});
}

void HandMic::step(int by) {
    const std::string what = display_.services.setting("mic.up_down", "tune");
    if (what == "memories") return memories_.step(by);
    if (what == "band") return display_.services.listen("Radio", "band", {{"by", by}});
    display_.turn({what == "volume" ? Knob::volume : Knob::big, what == "volume" ? 2 * by : by, false, true});
}
}  // namespace ox
