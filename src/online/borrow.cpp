#include "borrow.hpp"

#include "online.hpp"

namespace ox::online {
Borrow::Borrow(Online& online, Wanted wanted, std::function<void()> there,
               std::function<void(const std::string&)> lost)
    : online_(online), wanted_(std::move(wanted)), arrived_(std::move(there)), lost_(std::move(lost)) {
    online_.borrowed_by(this);  // throws when there is one
    online_.ask_radio().listen(
        "borrow",
        {{"why", wanted_.why}, {"speaker", wanted_.speaker}, {"touch", "end"}, {"no_sending", true}},
        [this, alive = std::weak_ptr(alive_)](const Answer& a) {
            if (!alive.lock()) return;
            if (!a.ok) return lose(a.error);
            has_ = true;
            // Not before: without the borrow it would be the person's own dial that turns.
            tune();
        });
}

Borrow::~Borrow() {
    online_.borrowed_by(nullptr);
    online_.ask_radio().listen("give_back", json::object(), [](const Answer&) {});
}

void Borrow::move(int64_t hz) {
    wanted_.hz = hz;
    if (has_) tune();
}

void Borrow::tune() {
    Client& radio = online_.ask_radio();
    const auto told = [this, alive = std::weak_ptr(alive_)](const Answer& a) {
        if (alive.lock() && !a.ok) lose(a.error);
    };
    if (!moves_ && wanted_.untouched)
        radio.listen("receive", {{"radio.nr", false}, {"radio.nb", false}, {"radio.notch", false}}, told);
    radio.listen("tune", {{"hz", wanted_.hz}, {"mode", wanted_.mode}},
                 [this, told, move = ++moves_, alive = std::weak_ptr(alive_)](const Answer& a) {
                     if (!alive.lock() || move != moves_) return;
                     if (!a.ok) return told(a);
                     arrived_();
                 });
    if (moves_ == 1 && wanted_.high_hz)
        radio.listen("filter", {{"low_hz", wanted_.low_hz}, {"high_hz", wanted_.high_hz}}, told);
}

void Borrow::lose(const std::string& why) {
    has_ = false;
    const auto lost = lost_;  // as this may be gone before it returns
    lost(why);
}

void Borrow::radio_says(const json& state) {
    if (!has_) return;
    const json by = state.is_object() ? state.value("borrowed", json()) : json();
    if (!by.is_object() || by.value("by", "") != "online") lose("Somebody took the radio back.");
}
}  // namespace ox::online
