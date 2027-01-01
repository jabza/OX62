#include "message_row.hpp"

#include <algorithm>
#include <cmath>

#include "../moment.hpp"
#include "../words.hpp"
#include "common/bands.hpp"
#include "message.hpp"

namespace ox {
constexpr const char* explained_name = "display.message_row";  // what Settings keeps it under
constexpr uint32_t to_see_it_ms = 1000;
constexpr uint32_t a_moment = 500;

MessageRow::MessageRow(Display& display)
    : display_(display),
      messages_(display.services, "Sound", "messages", [this] { display_.changed(); }),
      explained_(display.services, "Settings", "kept", [] {}, {{"name", explained_name}}) {}

void MessageRow::follow(bool on_screen) {
    const Whom now = kind() == Kind::morse ? their_call(display_) : Whom();
    // Also when the row was away: the finger remembers the button as it was.
    if (on_screen && now.call != seen_ && (on_screen_ || !seen_.empty())) changed_ms_ = std::max(now_ms(), 1u);
    if (on_screen) seen_ = now.call;
    whom_ = now;
    on_screen_ = on_screen;
}

MessageRow::Kind MessageRow::kind() const {
    const auto& radio = display_.known.radio;
    const auto mode = mode_from(radio.get("mode", ""));
    if (!mode) return Kind::voice;
    const Part* part = part_at(radio.get("hz", int64_t(0)), display_.known.region());
    if (*mode == Mode::wfm || (part && part->use == Use::airband)) return Kind::listening;
    switch (group_of(*mode)) {
        case Group::morse:
            return Kind::morse;
        case Group::digital:
            return Kind::digital;
        default:
            return Kind::voice;
    }
}

// "CQ CQ DE..." of a longer one.
static std::string beginning(const std::string& text) {
    constexpr size_t letters = 10;
    if (text.size() <= letters) return text;
    const size_t space = text.rfind(' ', letters);
    return text.substr(0, space == std::string::npos || space == 0 ? letters : space) + "...";
}

static bool is_empty(const json& message, bool morse) {
    return morse ? field(message, "text", "").empty() : !(field(message, "seconds", 0.) > 0);
}

Button MessageRow::button(const json& message, Kind kind) {
    const int n = field(message, "n", 0);
    const bool morse = kind == Kind::morse, empty = is_empty(message, morse);
    const std::string name = field(message, "name", "");
    const auto open = [this, n](const Press&) { open_message(display_, n); };

    const json& now = display_.known.sound["message"];
    const std::string state = field(now, "n", 0) == n ? field(now, "state", "") : "";
    if (state == "sending" || state == "waiting") {
        const std::string left =
            std::to_string(int(std::ceil(std::clamp(field(now, "left_s", 0.), 0., 999.))));
        // Never message_send, though it stops the one that's being sent: that one may just have ended, and
        // then it would begin again.
        const auto stop = [this](const Press&) { display_.services.end("Sound", "message_stop"); };
        // There's nothing under hold, so it stops when your finger comes down.
        const bool sends = state == "sending";
        Button button(name, sends ? tr("Stop {1} s", {left}) : tr("Again {1} s", {left}), stop);
        button.stops = true;
        return button.looks(sends ? ButtonLook::Is::danger : ButtonLook::Is::waits);
    }

    const bool to_them = morse && names_them(message);
    const auto send = [this, message, to_them, whom = whom_](const Press& press) {
        // Your finger was on its way when another callsign came.
        if (to_them && whom.certain && changed_ms_ && now_ms() - changed_ms_ < to_see_it_ms)
            return display_.say(tr("The callsign has just changed. Press again."), MessageLook::Kind::warn);
        send_message(display_, press, message, whom);
    };
    if (kind == Kind::digital || kind == Kind::listening) {
        const double seconds = field(message, "seconds", 0.);
        return Button(name, seconds > 0 ? tr("{1} s", {number(std::max(seconds, 1.))}) : "", send)
            .cannot(kind == Kind::digital ? tr("Messages work in voice modes and Morse.")
                                          : tr("FM radio and airband are only for listening."));
    }
    if (empty) {
        Button button = Button(name, morse ? tr("Hold to write") : tr("Hold to record"), send, open)
                            .cannot(morse ? tr("This message is empty. Hold to write it.")
                                          : tr("This message is empty. Hold to record it."));
        button.holds_anyway = true;
        return button;
    }
    return Button(name,
                  to_them && !whom_.call.empty() ? whom_.words()
                  : morse                        ? beginning(spelled(display_, field(message, "text", "")))
                          : tr("{1} s", {number(std::max(field(message, "seconds", 0.), 1.))}),
                  send, open);
}

// Whoever presses Stop just as the message ends, or twice, doesn't want it to go out again.
void MessageRow::follow_stop() {
    const json& now = display_.known.sound["message"];
    const std::string state = field(now, "state", "");
    const int stops = state == "sending" || state == "waiting" ? field(now, "n", 0) : 0;
    if (stops_ && stops != stops_) {
        ended_ = stops_;
        ended_ms_ = now_ms();
    }
    stops_ = stops;
}

Buttons MessageRow::buttons() {
    Buttons row;
    follow_stop();
    const Kind now = kind();
    for (size_t i = 0; i < row.size(); ++i) {
        const json& message = messages_.row(int(i));
        if (!message.is_object()) continue;
        row[i] = button(message, now);
        if (field(message, "n", 0) == ended_ && !row[i].stops)
            row[i].press = [this, does = row[i].press](const Press& press) {
                if (now_ms() - ended_ms_ >= a_moment) does(press);
            };
        if (!messages_.known()) row[i].cannot(tr("Sound is restarting."));
    }
    return row;
}

void MessageRow::shown() {
    if (said_ || !messages_.known() || !explained_.known()) return;
    const Kind now = kind();
    if (now != Kind::voice && now != Kind::morse) return;
    bool any = false;
    for (int i = 0; i < messages_.rows(); ++i) any |= !is_empty(messages_.row(i), now == Kind::morse);
    if (!any) return;
    said_ = true;
    if (*explained_ == true) return;
    display_.say(tr("A press sends it. Hold to change it."), MessageLook::Kind::info);
    display_.services.change("Settings", "keep", {{"name", explained_name}, {"value", true}});
}
}  // namespace ox
