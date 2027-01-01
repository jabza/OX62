#include "receiving.hpp"

#include <utility>

#include "../hostile.hpp"
#include "../online.hpp"

namespace ox::online::weather {
namespace {
constexpr double look_s = 2;  // how often the timetable is looked at
constexpr char cannot[] = "Digital modes can't read this now. Try again in a minute.";
}  // namespace

Receiving::Receiving(Online& online, std::string what, int64_t hz, std::function<void()> changed,
                     std::function<void(const std::string&)> ended)
    : online_(online),
      digital_(online.bus(), "Digital"),
      what_(std::move(what)),
      changed_(std::move(changed)),
      ended_(std::move(ended)) {
    go_to(hz);
    digital_.look("places", {{"mode", what_ == "ships" ? "navtex" : "wefax"}}, [this](const Answer& a) {
        if (!a.ok) return end(cannot);
        borrow(a.value);
    });
    digital_.follow("state", [this](const json& s) {
        if (opened_ && text_of(s, "by", 10) != "online") end("Digital modes has the radio.");
    });
    digital_.on_presence([this](bool there) {
        if (!there && asked_) end("Digital modes stopped.");
    });
    timer_ = online_.loop().every(online_.clock().lasting(look_s), [this] { follow(); });
}

Receiving::~Receiving() {
    online_.loop().cancel(timer_);
    if (asked_) digital_.listen("close", json::object(), [](const Answer&) {});
}

void Receiving::go_to(int64_t hz) {
    plan_.reset();
    coming_.reset();
    if (!hz) plan_.emplace();
    tune(hz ? hz : plan_->now(online_.clock().now(), {}).hz);
}

void Receiving::tune(int64_t hz) {
    if (hz == hz_) return;
    hz_ = hz;
    coming_.reset();
    if (borrow_) borrow_->move(hz_ - (what_ == "ships" ? 1000 : 1500));
    changed_();
}

void Receiving::follow() {
    if (plan_ && !over_) tune(plan_->now(online_.clock().now(), coming_).hz);
}

// The speaker stays on: whoever hears a chart coming in knows that it works.
void Receiving::borrow(const json& filter) {
    Wanted w{.why = "weather",
             .hz = hz_ - (what_ == "ships" ? 1000 : 1500),
             .mode = "usb",
             .low_hz = static_cast<int>(number_of(filter, "low_hz").value_or(0)),
             .high_hz = static_cast<int>(number_of(filter, "high_hz").value_or(0)),
             .speaker = true,
             .untouched = true};
    try {
        borrow_ = std::make_unique<Borrow>(
            online_, std::move(w), [this] { there(); }, [this](const std::string& why) { end(why); });
    } catch (const Refused& e) {
        end(e.what());
    }
}

// Only the first time is there something to do. Digital follows the radio from then on.
void Receiving::there() {
    if (std::exchange(asked_, true)) return;
    json open{{"mode", what_ == "ships" ? "navtex" : "wefax"}};
    if (plan_ && plan_->joined()) open["kind"] = "now";
    digital_.listen("open", open, [this](const Answer& a) {
        if (!a.ok) return end(a.error.empty() ? cannot : a.error);
        opened_ = true;
    });
}

// Not at once, as this is deleted then, and it may be one of Digital's answers that has led here.
void Receiving::end(const std::string& why) {
    if (std::exchange(over_, true)) return;
    online_.loop().post([this, why, alive = std::weak_ptr(alive_)] {
        if (alive.expired()) return;
        const auto ended = ended_;
        ended(why);
    });
}
}  // namespace ox::online::weather
