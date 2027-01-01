#include "check.hpp"

#include <cmath>

#include "../hostile.hpp"
#include "../online.hpp"

namespace ox::online::bands {
namespace {
constexpr double turn_s = 15, on_a_band_s = 2 * turn_s;
// A turn is read a first time before its end. What is read after it begins within a second.
constexpr double just_after_s = 1, look_again_s = 0.1;
constexpr double latest_s = 2.5;       // Digital takes a turn of which a fifth is missing, 3 seconds
constexpr double last_reading_s = 15;  // the last band is read in peace
constexpr double ready_in_s = 2;       // the radio and the reader, before the first turn
}  // namespace

Check::Check(Online& online, std::function<void()> changed, std::function<void(const std::string&)> ended)
    : online_(online),
      digital_(online.bus(), "Digital"),
      changed_(std::move(changed)),
      ended_(std::move(ended)) {
    digital_.look("places", {{"mode", "ft8"}}, [this](const Answer& a) {
        if (!a.ok) return end("FT8 can't be read now. Try again in a minute.");
        begin(a.value);
    });
    digital_.follow("state", [this](const json& s) { digital_says(s); });
    digital_.on_presence([this](bool there) {
        if (!there && asked_) end("Digital modes stopped.");
    });
}

Check::~Check() {
    online_.loop().cancel(timer_);
    if (asked_) digital_.listen("close", json::object(), [](const Answer&) {});
}

void Check::begin(const json& places) {
    for (const json& p : list_of(places, "places"))
        places_.push_back({text_of(p, "band", 8), static_cast<int64_t>(number_of(p, "hz").value_or(0))});
    if (places_.empty()) return end("FT8 can't be read now. Try again in a minute.");
    Wanted w{.why = "check",
             .hz = places_[0].hz,
             .mode = text_of(list_of(places, "places")[0], "mode", 8),
             .low_hz = static_cast<int>(number_of(places, "low_hz").value_or(0)),
             .high_hz = static_cast<int>(number_of(places, "high_hz").value_or(0)),
             .speaker = false,
             .untouched = true};
    borrow_ = std::make_unique<Borrow>(
        online_, std::move(w), [this] { there(); }, [this](const std::string& why) { end(why); });
}

// Only the first time is there something to do. Digital follows the radio from then on.
void Check::there() {
    if (std::exchange(asked_, true)) return;
    digital_.listen("open", {{"mode", "ft8"}}, [this](const Answer& a) {
        if (!a.ok) return end(a.error);
        opened_ = true;
        first_turn_ = std::ceil((online_.clock().now() + ready_in_s) / turn_s) * turn_s;
        at(turn_ends() + just_after_s);
        changed_();
    });
}

double Check::turn_ends() const {
    return first_turn_ + on_a_band_s * static_cast<double>(now_ + 1);
}

void Check::at(double utc) {
    online_.loop().cancel(timer_);
    timer_ = online_.loop().after(online_.clock().until(utc), [this] {
        timer_ = 0;
        go_on();
    });
}

void Check::go_on() {
    const double now = online_.clock().now();
    const bool last = now_ + 1 == places_.size();
    if (reading_ && now < turn_ends() + (last ? last_reading_s : latest_s)) return at(now + look_again_s);
    if (last) return end("");
    borrow_->move(places_[++now_].hz);
    at(turn_ends() + just_after_s);
    changed_();
}

void Check::digital_says(const json& state) {
    if (!opened_ || ended_already_) return;
    if (text_of(state, "by", 10) != "online") return end("Digital modes has the radio.");
    reading_ = text_of(state, "doing", 12) == "reading";
    if (text_of(state, "notice", 80).starts_with("No sound")) end("Check stopped: no sound from the radio.");
}

// Not at once, as this is deleted then, and it may be one of Digital's answers that has led here.
void Check::end(const std::string& why) {
    if (std::exchange(ended_already_, true)) return;
    online_.loop().cancel(std::exchange(timer_, 0));
    online_.loop().post([this, why, alive = std::weak_ptr(alive_)] {
        if (alive.expired()) return;
        const auto ended = ended_;
        ended(why);
    });
}

json Check::state() const {
    json j{{"band", ""}, {"number", 0}, {"of", places_.size()}, {"ends_time", nullptr}};
    if (!opened_) return j;
    j["band"] = places_[now_].band;
    j["number"] = now_ + 1;
    j["ends_time"] = first_turn_ + on_a_band_s * static_cast<double>(places_.size());
    return j;
}
}  // namespace ox::online::bands
