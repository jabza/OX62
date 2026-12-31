#include "playback.hpp"

#include <algorithm>
#include <cmath>

#include "../moment.hpp"
#include "../words.hpp"

namespace ox {
constexpr double minute_s = 60;
constexpr uint32_t settle_ms = 150;        // after the last click, so that the sound doesn't chatter
constexpr uint32_t patience_ms = 1000;     // for Sound to be where it was asked to go
constexpr uint32_t same_minute_ms = 3000;  // as long as the screen says that it's saved

Playback::Playback(Display& display) : display_(display) {}

double Playback::told_s() const {
    const auto& sound = display_.known.sound;
    const json& playing = sound["playing"];
    if (!sound.known() || !field(playing, "past", false)) return 0;
    return std::clamp(field(playing, "behind_s", 0.), 0., minute_s);
}

double Playback::behind_s() const {
    const double back = wish_s_.value_or(told_s());
    return back < .5 ? 0 : back;
}

double Playback::kept_s() const {
    if (!sound_ || !sound_->known()) return 0;
    const double has = field((*sound_)["back"], "has_s", 0.);
    return std::clamp(has + since_told_s(), 0., minute_s);
}

// ---- opening and closing

void Playback::press() {
    if (records()) {
        stop_recording();
        if (!open()) return;
    }
    if (open()) return close();
    sound_ = std::make_unique<Look>(display_.services, "Sound", "state", [this] {
        told_ms_ = now_ms();
        display_.changed();
    });
}

void Playback::close() {
    if (!open()) return;
    if (behind_s() > 0) go(0, Sends::now);
    sound_.reset();
}

// ---- back and forward

void Playback::go(double back_s, Sends when) {
    // With nothing kept yet Sound is asked all the same: it has the sentence for it.
    if (kept_s() >= 1) back_s = std::min(back_s, kept_s());
    wish_s_ = back_s < .5 ? 0 : back_s;
    asked_ = false;
    wished_ms_ = now_ms();
    if (when == Sends::now) ask_sound();
}

void Playback::ask_sound() {
    asked_ = true;
    wished_ms_ = now_ms();
    if (*wish_s_ > 0)
        display_.services.listen("Sound", "play", {{"back_s", *wish_s_}});
    else
        display_.services.listen("Sound", "play_stop");
}

void Playback::turn(const Turn& turn) {
    if (turn.knob != Knob::inner) return;
    const double now = std::round(behind_s()), next = std::max(now - turn.clicks * (turn.quick ? 5 : 1), 0.);
    if (next != now) go(next, Sends::after_the_last_click);
}

void Playback::follow() {
    const auto& radio = display_.known.radio;
    json tuned{radio["hz"], radio["mode"], radio["vfo"]};
    const json before = std::exchange(tuned_, tuned);
    if (display_.known.sending()) {
        wish_s_.reset();
    } else if (!before.is_null() && before != tuned) {
        // What was heard back then was something else. Sound stops at a new frequency and mode by itself, but
        // two VFOs can have the same.
        if (told_s() > 0) display_.services.listen("Sound", "play_stop");
        wish_s_.reset();
    }
    if (!wish_s_) return;
    const uint32_t passed = now_ms() - wished_ms_;
    if (!asked_) {
        if (passed >= settle_ms) ask_sound();
    } else if (std::abs(told_s() - *wish_s_) < .3 || passed >= patience_ms) {
        wish_s_.reset();
    }
}

bool Playback::moves() const {
    return bool(wish_s_);
}

// ---- recording

// Also while Sound's word for it is still on its way.
bool Playback::records() const {
    return recording().is_object() || (record_asked_ms_ && now_ms() - *record_asked_ms_ < patience_ms);
}

// A second quick press would only save the same minute again.
void Playback::save_last_minute() {
    if (minute_saved_ms_ && now_ms() - *minute_saved_ms_ < same_minute_ms) return;
    minute_saved_ms_ = now_ms();
    display_.services.listen(
        "Sound", "record", {{"last_s", minute_s}},
        [this](const json&) { display_.say(tr("Last minute saved in Logbook.")); },
        [this] { minute_saved_ms_.reset(); });
}

void Playback::start_recording() {
    if (records()) return stop_recording();
    if (wish_s_ && !asked_) ask_sound();  // it begins with the moment you've just turned to
    wish_s_.reset();                      // and then you're live
    record_asked_ms_ = now_ms();
    display_.services.listen("Sound", "record", json::object(), {}, [this] { record_asked_ms_.reset(); });
}

void Playback::stop_recording() {
    record_asked_ms_.reset();
    display_.services.listen("Sound", "record_stop", json::object(),
                             [this](const json&) { display_.say(tr("Recording saved in Logbook.")); });
}

static std::string how_long(double seconds) {
    const int all = int(std::clamp(seconds, 0., 359'999.)), hours = all / 3600;
    char text[16];
    if (hours)
        snprintf(text, sizeof text, "%d:%02d:%02d", hours, all / 60 % 60, all % 60);
    else
        snprintf(text, sizeof text, "%d:%02d", all / 60, all % 60);
    return text;
}

// ---- what it shows

Buttons Playback::buttons() {
    Button record;
    if (recording().is_object()) {
        const double since = field(recording(), "since", double(utc_now()));
        record = Button(tr("Record"), how_long(double(utc_now()) - since), [this](const Press&) {
                     stop_recording();
                 }).looks(ButtonLook::Is::chosen);
        record.runs = true;
        record.stops = true;
    } else {
        record = Button(tr("Record"), false, [this](const Press&) { start_recording(); });
    }
    Button live(tr("Back to"), tr("Live"), [this](const Press&) { go(0, Sends::now); });
    if (behind_s() == 0) live.cannot(tr("You're live already."));
    return {Button(tr("Last minute"), tr("Save"), [this](const Press&) { save_last_minute(); }),
            std::move(record),
            Button(tr("Recordings"), tr("Open"),
                   [this](const Press&) {
                       close();
                       display_.open_app("logbook", "recordings");
                   }),
            Button(tr("Skip back"), tr("10 s"),
                   [this](const Press&) { go(std::round(behind_s()) + 10, Sends::now); }),
            std::move(live)};
}

KnobLook Playback::knob() const {
    const double back = behind_s();
    return {tr("Playback"), back > 0 ? tr("-{1} s", {number(back)}) : tr("Live"), true};
}

MinuteLook Playback::line() const {
    const auto place = [](double seconds_ago) {
        return int(std::lround((1 - std::clamp(seconds_ago, 0., minute_s) / minute_s) * 1000));
    };
    MinuteLook look;
    look.at = place(behind_s());
    if (!sound_) return look;
    // The holes are told from the oldest to the newest, and get older until Sound tells them again.
    int from = place(kept_s());
    const json& holes = field((*sound_)["back"], "holes");
    if (holes.is_array())
        for (const json& hole : holes) {
            if (!hole.is_array() || hole.size() != 2 || !hole[0].is_number() || !hole[1].is_number())
                continue;
            const int begins = place(hole[0].get<double>() + since_told_s()),
                      ends = place(hole[1].get<double>() + since_told_s());
            if (begins > from) look.heard.push_back({from, begins});
            from = std::max(from, ends);
        }
    if (from < 1000) look.heard.push_back({from, 1000});
    return look;
}

void draw_minute(Canvas& c, const MinuteLook& look) {
    using enum Colour;
    const bool one_bit = theme().one_bit;
    draw_knob_ground(c);
    constexpr int wide = 368, edge = 9;
    const int middle = c.box.y + 15;
    const int before = c.words(tr("-60 s"), Role::small, text_dim, float(c.box.x + edge), float(middle));
    const int after = c.words(tr("LIVE"), Role::small, accent, float(c.box.x + c.box.w - edge), float(middle),
                              {Side::right});
    // As far from the one word as from the other.
    const int left = c.box.x + edge + before + (c.box.w - 2 * edge - before - after - wide) / 2;
    const auto x_of = [&](int thousandths) { return left + thousandths * wide / 1000; };

    const Box way{left, middle - 4, wide, 9};
    c.fill(way, track, 4);
    c.frame(way, track_line, 1, 4);
    for (const auto& part : look.heard) {
        const int from = x_of(part.from), to = x_of(std::min(part.to, look.at));
        if (to > from) c.fill({from, way.y, to - from, way.h}, fill, to - from >= 9 ? 4 : 0);
    }
    for (int quarter = 1; quarter < 4; ++quarter)
        c.fill({left + quarter * wide / 4, way.y, 1, way.h}, one_bit ? track : text_dim);

    const int x = x_of(look.at);
    if (!one_bit) c.fill({x - 12, middle - 12, 24, 24}, sel_border, 12);
    c.fill({x - 10, middle - 10, 20, 20}, one_bit ? row : knob, 10);
    if (one_bit) c.frame({x - 10, middle - 10, 20, 20}, knob, 3, 10);
}
}  // namespace ox
