#include "notices.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "common/paths.hpp"
#include "display.hpp"
#include "moment.hpp"
#include "words.hpp"

namespace ox {
namespace {
using enum MessageLook::Kind;

constexpr uint32_t half_a_minute = 30'000, five_minutes = 300'000;
constexpr uint32_t a_restart = 15'000;  // away for longer than this, and somebody switched it off
constexpr int countdown_s = 30;         // Radio's, before the empty battery switches it off
constexpr uint32_t just_now = 1500;     // a touch that long ago is what ended something
constexpr uint32_t stuck_ms = 10'000;   // nobody keys that long without a pause

struct Name {
    const char *service, *name;
};
// Display itself is told from a file, as it can't see its own end.
constexpr Name names[] = {{"Radio", "The radio part"},
                          {"Settings", "Settings"},
                          {"Sound", "Sound"},
                          {"Stations", "Station names"},
                          {"Digital", "Digital modes"},
                          {"Morse", "Morse"},
                          {"Scanner", "Scanner"},
                          {"Antenna", "Antenna check"},
                          {"Activity", "Online"},
                          {"Web", "The web page"},
                          {"Mcp", "MCP"},
                          {"Usb", "The USB cable"},
                          {"System", "System"}};

// There while the screen runs, and still there after it has stopped without meaning to.
std::string mark() {
    return paths::run("display-runs");
}
}  // namespace

std::string part_name(const std::string& service) {
    for (const Name& one : names)
        if (service == one.service) return tr(one.name);
    return service;
}

std::string keeps_stopping(const std::string& service) {
    return tr("{1} keeps stopping. See System, About, Fault reports.", {part_name(service)});
}

Notices::Notices(Display& display)
    : display_(display),
      tuner_(display.services, "Radio", "atu", [this] { display_.changed(); }),
      stopped_(display.services, "Radio", "stopped", [this] { display_.changed(); }),
      versions_(display.services, "System", "versions", [this] { display_.changed(); }) {
    key_down_since_ = now_ms();
    for (const Name& one : names) parts_.push_back({one.service, one.name, {}, false, false, false, {}});
    for (Part& part : parts_)
        part.watch =
            display.services.bus.on_presence(std::string("org.ox62.") + part.service,
                                             [this, &part](bool there) { came_or_went(part, there); });
    std::error_code none;
    if (std::filesystem::exists(mark(), none)) display.say_anywhere(tr("The screen has restarted."), info);
    std::filesystem::create_directories(paths::run(""), none);
    std::ofstream(mark()) << '\n';
}

Notices::~Notices() {
    std::error_code none;
    std::filesystem::remove(mark(), none);
}

const Notices::Part* Notices::part(const std::string& service) const {
    const auto it = std::ranges::find_if(parts_, [&](const Part& p) { return service == p.service; });
    return it == parts_.end() ? nullptr : &*it;
}

bool Notices::not_working(const std::string& service) const {
    const Part* p = part(service);
    return p && p->given_up;
}

bool Notices::running(const std::string& service) const {
    const Part* p = part(service);
    return p && p->there;
}

void Notices::came_or_went(Part& part, bool there) {
    if (part.there == there) return;
    part.there = there;
    display_.changed();
    if (!there) return part.stops.push_back(now_ms());
    part.given_up = false;
    const bool before = std::exchange(part.seen, true);
    if (!before || part.stops.empty() || now_ms() - part.stops.back() > a_restart) return;
    if (part.service == std::string("Radio"))
        return display_.say_anywhere(tr("The radio part has restarted."), info);
    display_.say_anywhere(tr("{1} stopped and has restarted.", {tr(part.name)}), info);
}

// With the wrong plug the keyer makes dash after dash, so a pause is only what's longer than between two of
// them: two dots. The power is told about 10 times a second.
void Notices::look_at_key() {
    const auto& known = display_.known;
    const json& sending = known.radio["sending"];
    const uint32_t now = now_ms();
    const bool by_key = field(sending, "why", "") == "morse" && field(sending, "by", "") == "radio";
    if (by_key && known.meter.get("watts", 0.) > 0) {
        key_last_down_ = now;
    } else {
        const int wpm = std::clamp(display_.services.setting("morse.wpm", 18), 5, 50);
        if (now - key_last_down_ >= std::max(2400u / uint32_t(wpm), 170u)) key_down_since_ = now;
    }
    const bool stuck = now - key_down_since_ >= stuck_ms;
    if (std::exchange(key_stuck_, stuck) != stuck) display_.changed();
}

void Notices::tick() {
    look_at_key();
    look_at_warning();
    const uint32_t now = now_ms();
    for (Part& part : parts_) {
        std::erase_if(part.stops, [&](uint32_t when) { return now - when > five_minutes; });
        // systemd starts it again within a second, but not after the third time.
        if (part.there || part.given_up || part.stops.size() < 3 || now - part.stops.back() < 5000) continue;
        part.given_up = true;
        display_.say_anywhere(keeps_stopping(part.service), err);
    }
    if (battery_told_ && now - *battery_told_ >= five_minutes) {
        battery_told_.reset();
        look_at_battery();
    }
}

void Notices::look() {
    look_at_step();
    look_at_antenna();
    look_at_warning();
    look_at_headphones();
    look_at_borrowing();
    look_at_the_web();
    look_at_battery();
    look_at_chip();
    look_at_wr12();
}

void Notices::look_at_wr12() {
    const Look& wr12 = display_.known.wr12;
    if (!wr12.known()) return;
    // What happened before we started is no news.
    const int number = field(wr12["news"], "number", 0);
    if (std::exchange(wr12_news_, number).value_or(number) != number && number)
        display_.say_anywhere(field(wr12["news"], "text", ""),
                              field(wr12["news"], "good", false) ? ok : warn);

    const std::string question = wr12.get("question", "");
    if (question == wr12_asked_) return;
    if (std::exchange(wr12_card_, false)) display_.answered(Card::Rank::question);
    wr12_asked_.clear();
    if (question.empty() || display_.says_something()) return;  // it would cover the message
    wr12_asked_ = question;
    ask_about_wr12();
}

// Until it's answered nothing can be sent. Closing it answers nothing: button 1 is GEN and APP as well.
void Notices::ask_about_wr12() {
    // Whoever answers has to see what is in the antenna line, so nobody does from the web page.
    const auto says = [this](bool on) {
        return [this, on](const Press& press) {
            wr12_card_ = false;
            if (press.at_radio) return display_.services.change("Radio", "wr12", {{"on", on}});
            wr12_asked_.clear();
            display_.say(tr("Answer this at the radio."), warn);
        };
    };
    Card card;
    card.danger = false;
    card.otherwise = [this] { wr12_card_ = false; };
    if (display_.known.wr12.get("question", "") == std::string("is_it_one")) {
        card.look.title = tr("Is this a WR12?");
        card.look.lines = {tr("Some GPS receivers look the same to the radio."),
                           tr("Nothing can be sent until you say which it is.")};
        card.safe = tr("Not now");
        card.other = tr("No");
        card.other_then = says(false);
        card.deed = tr("It's a WR12");
        card.then = says(true);
    } else {
        card.look.title = tr("Is the WR12 out of the antenna line?");
        card.look.lines = {tr("It was unplugged while it listened, and sending into it could break it."),
                           tr("Take it out, or plug it in again.")};
        card.safe = tr("Not yet");
        card.deed = tr("It's out");
        card.then = says(false);
    }
    wr12_card_ = true;
    display_.ask(std::move(card));
}

void Notices::step_asked() {
    step_asked_ = now_ms();
}

void Notices::look_at_step() {
    const int step = display_.known.radio.get("step_hz", 0);
    if (std::exchange(step_, step) == step || step <= 0) return;
    if (step_asked_ && now_ms() - *step_asked_ < 1000)
        display_.say_anywhere(tr("Step {1}", {span(step)}), info, 2000);
}

void Notices::look_at_antenna() {
    const auto& known = display_.known;
    // Once in each transmission.
    if (!known.sending())
        lowered_ = false;
    else if (known.radio.get("lowered", false) && !std::exchange(lowered_, true))
        display_.say_anywhere(tr("Bad antenna match, so the power is lower."), warn);

    if (!tuner_.known()) return;
    const bool tuning = tuner_.get("tuning", false);
    if (std::exchange(tuning_, tuning) == tuning) return;
    if (tuning) return display_.say_anywhere(tr("Tuning..."), info);
    const std::string result = tuner_.get("result", "");
    if (result == "matched") {
        char swr[8];
        snprintf(swr, sizeof swr, "%.1f", std::clamp(tuner_.get("swr", 1.), 1., 99.));
        display_.say_anywhere(tr("Tuned. SWR {1}", {swr}));
    } else if (result == "no_match") {
        display_.say_anywhere(tr("No match found. Try the other antenna or a new length."), warn);
    } else if (result == "did_not_start") {
        display_.say_anywhere(tr("The tuner didn't start."), warn);
    }
}

// What the radio warns of: too hot, too cold, too little power. Some come and go many times a minute, so the
// same one isn't said again at once, and not before five minutes when nobody sends.
void Notices::look_at_warning() {
    const std::string warning = display_.known.radio.get("warning", "");
    if (warning.empty()) return;
    const uint32_t again = display_.known.sending() ? half_a_minute : five_minutes;
    if (warning == warned_of_ && now_ms() - warned_ < again) return;
    warned_of_ = warning;
    warned_ = now_ms();
    display_.say_anywhere(warning, warn);
}

// The radio chip makes the tone of the key, and it doesn't come to Linux. Once for each time they're put on.
void Notices::look_at_headphones() {
    const auto& known = display_.known;
    const json& sending = known.radio["sending"];
    if (known.sound.get("output", "") != "headset") {
        tone_told_ = false;
    } else if (field(sending, "why", "") == "morse" && field(sending, "id").is_null() &&
               !std::exchange(tone_told_, true)) {
        display_.say_anywhere(tr("Bluetooth headphones don't have your own Morse tone."), info);
    }
}

void Notices::look_at_borrowing() {
    const auto& radio = display_.known.radio;
    const bool mcp = field(radio["borrowed"], "by", "") == "mcp";
    if (std::exchange(mcp_, mcp) == mcp) return;
    if (mcp)
        display_.say_anywhere(
            tr("MCP is listening on {1} MHz. Touch anything to stop it.", {mhz(radio.get("hz", 0.))}), info);
    else if (radio.known() && display_.untouched_ms() < just_now)
        display_.say_anywhere(tr("You have the radio back."));
}

void Notices::look_at_the_web() {
    const auto& radio = display_.known.radio;
    const json& control = radio["control"];
    const bool web = field(control, "who", "radio") == "web" && !field(control, "name", "").empty();
    if (std::exchange(web_, web) != web && web && !radio["sending"].is_object())
        display_.say_anywhere(
            tr("{1} is in control. Touch anything to take over.", {field(control, "name", "")}), info);
    if (!stopped_.known()) return;

    // What had already ended when the screen started isn't news.
    const int64_t id = stopped_.get("id", int64_t(0));
    if (!cut_off_) cut_off_ = id;
    if (*cut_off_ == id) return;
    cut_off_ = id;
    const std::string name = stopped_.get("name", ""), why = stopped_.get("why", "");
    const bool touched = std::exchange(touched_web_, false);
    if (name.empty()) {
        if (display_.sent_by_talk(id)) display_.say_anywhere(why, warn);
    } else if (touched) {
        display_.say_anywhere(tr("Stopped {1}, you have control.", {name}));
    } else if (why.starts_with("The connection dropped")) {
        display_.say_anywhere(tr("{1}'s connection dropped, so it stopped sending.", {name}), warn);
    }
}

void Notices::look_at_battery() {
    const auto& power = display_.known.power;
    if (!power.known()) return;
    const bool plugged_in = power.get("plugged_in", false);
    const int percent = power.get("percent", 100), left = power.get("switching_off_in_s", -1);

    if (percent > 5 || plugged_in) {
        battery_told_.reset();
    } else if (power.get("steady", false) && left < 0 && !battery_told_) {
        battery_told_ = now_ms();
        display_.say_anywhere(tr("Battery {1}%. Plug the radio in.", {std::to_string(percent)}), err);
    }

    if (std::exchange(seconds_left_, left) == left) return;
    if (left <= 0) {
        display_.answered(Card::Rank::battery);
        if (left < 0 && plugged_in) display_.say_anywhere(tr("Plugged in, so the radio stays on."));
        return;
    }
    Card card;
    card.rank = Card::Rank::battery;
    card.look.title = tr("The battery is empty");
    card.look.lines = {left == 1 ? tr("Switching off in 1 second.")
                                 : tr("Switching off in {1} seconds.", {std::to_string(left)}),
                       plugged_in || power.get("weak_charger", false)
                           ? tr("This charger is too weak to keep it on.")
                           : tr("Plug the radio in to keep it on.")};
    card.look.progress = std::min(left, countdown_s) * 1000 / countdown_s;
    card.no_way_out = true;
    card.danger = false;
    card.deed = tr("Switch off");
    card.then = [this](const Press&) { display_.services.change("System", "switch_off"); };
    display_.ask(std::move(card));
}

void Notices::look_at_chip() {
    const auto& chip = display_.known.chip;
    if (!chip.known() || chip.get("updating", false)) return;
    // A chip whose firmware was only half written may not start again, so nobody is told to switch off then.
    const bool silent = chip.get("gone", false) && !field(versions_["radio_firmware"], "unfinished", false);
    if (std::exchange(silent_, silent) != silent) {
        if (!silent) return display_.answered(Card::Rank::battery);
        Card card;
        card.rank = Card::Rank::battery;
        card.look.title = tr("The radio chip doesn't answer");
        card.look.lines = {tr("Switch off, wait 10 seconds, and switch on again."),
                           tr("Press GEN to go on without it. Settings and the web page still work.")};
        card.no_way_out = true;
        card.danger = false;
        card.deed = tr("Switch off");
        card.then = [this](const Press&) { display_.services.change("System", "switch_off"); };
        card.otherwise = [] {};
        display_.ask(std::move(card));
    }
    const std::string firmware = chip.get("firmware", "");
    if (firmware.empty() || chip.get("expected", true) || std::exchange(firmware_told_, true)) return;
    display_.say_anywhere(
        tr("Radio firmware {1} isn't the one OX62 was tested with. See Updates.", {firmware}), warn);
}
}  // namespace ox
