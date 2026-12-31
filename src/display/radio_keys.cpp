// What the keys on top and at the side do wherever you are. Radio knows the rules; this only passes on the
// wish.
#include "common/bands.hpp"
#include "display.hpp"
#include "screens/app_here.hpp"
#include "screens/message.hpp"
#include "screens/number_pad.hpp"
#include "screens/settings.hpp"
#include "words.hpp"

namespace ox {
bool has_hold(Key key) {
    switch (key) {
        case Key::gen:
        case Key::app:
        case Key::key:
        case Key::msg:
        case Key::dfn:
        case Key::dfl:
        case Key::ssb:
        case Key::ab:
        case Key::atu:
        case Key::fst:
        case Key::volume:
            return true;
        default:
            return false;
    }
}

void switch_mcp(Display& display, bool quiet) {
    const bool on = !display.services.setting("mcp.on", false);
    display.services.set("mcp.on", on);
    if (!on) {
        if (!quiet) display.say(tr("MCP is off."));
        return;
    }
    display.services.look("Mcp", "connections", nullptr, [&display, quiet](const json& connections) {
        if (connections.is_array() && connections.empty())
            display.say(tr("MCP is on. Add a connection on the web page."), MessageLook::Kind::info);
        else if (!quiet)
            display.say(tr("MCP is on."));
    });
}

void radio_key(Display& display, const Press& press) {
    auto& ask = display.services;
    const std::string mode = display.known.radio.get("mode", "");
    const auto to = [&](const char* mode) { ask.listen("Radio", "mode", {{"mode", mode}}); };
    const auto change_mode = [&](const char* usual, const char* other) { to(mode == usual ? other : usual); };
    const auto hz = display.known.radio.get("hz", int64_t(0));
    const bool held = press.how == How::hold;
    switch (press.key) {
        case Key::am: {
            // One after the other. FM radio's wide FM only works on its own band, and there it comes first.
            if (mode == "am") return to("fm");
            if (mode == "fm") return to("sam");
            const bool fm_radio = hz >= 87'500'000 && hz <= 108'000'000;
            return to(fm_radio && mode != "wfm" ? "wfm" : "am");
        }
        case Key::cw:
            return change_mode("cw", "cw-r");
        case Key::ssb: {
            // Held, digital on or off on the same side. A press always leaves digital, so nobody gets stuck in it.
            if (held) return mode == "lsb" ? to("lsb-d") : mode == "lsb-d" ? to("lsb") : change_mode("usb-d", "usb");
            // From another mode it begins with the side that's usual there.
            const Band* band = band_at(hz, display.known.region());
            const bool lower = band ? band->start_mode == Mode::lsb : hz < 10'000'000;
            return lower ? change_mode("lsb", "usb") : change_mode("usb", "lsb");
        }
        case Key::ab:
            return ask.listen("Radio", "vfo", held ? json{{"copy", true}} : json{{"use", "other"}},
                              [&display, held](const json&) {
                                  if (held) display.say(tr("Both VFOs are the same now."));
                              });
        case Key::atu:
            if (held) return ask.send(press, "Radio", "tune_atu");
            return ask.set("radio.atu", !ask.setting("radio.atu", false));
        case Key::fst:
            if (held) return ask.listen("Radio", "lock", {{"on", !display.known.radio.get("locked", false)}});
            return ask.listen("Radio", "step", {{"by", 1}});
        case Key::band_up:
            return ask.listen("Radio", "band", {{"by", 1}});
        case Key::band_down:
            return ask.listen("Radio", "band", {{"by", -1}});
        case Key::volume: {
            display.volume.touched();
            display.changed();
            return held ? switch_mcp(display) : display.volume.next();
        }
        case Key::app:
            if (held) return open_app_here(display);
            if (display.front().kind.name == "apps") return display.main_screen();
            display.open_app("apps");
            return;
        case Key::mic_input:
            return go_to_frequency(display);
        // Held, each opens what its five buttons have no room for.
        case Key::key:
            return held ? open_setting(display, "morse.menu") : display.main_screen(press.key);
        case Key::msg:
            return held ? open_messages(display) : display.main_screen(press.key);
        case Key::dfn:
            return held ? open_setting(display, "radio.noise") : display.main_screen(press.key);
        case Key::dfl:
            return held ? open_setting(display, "filter.menu") : display.main_screen(press.key);
        case Key::gen:
            return display.main_screen(press.key);
        default:
            return;
    }
}
}  // namespace ox
