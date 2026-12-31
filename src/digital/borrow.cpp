#include "borrow.hpp"

#include <utility>

namespace ox::digital {
Borrow::Borrow(Bus& bus, std::function<void()> there, std::function<void(const std::string&)> lost)
    : radio_(bus, "Radio"), arrived_(std::move(there)), lost_(std::move(lost)) {}

void Borrow::take(const Wanted& wanted) {
    const Wanted before = std::exchange(wanted_, wanted);
    const bool again = wants_ && before.only_listens == wanted.only_listens;
    wants_ = true;
    if (!state_.is_object()) return;             // it's asked when Radio is there
    if (again && !has_ && !when_quiet_) return;  // it's asked already, and what it leads to looks at wanted_
    if (again && !when_quiet_)
        when_quiet([this, before] { set_up(before); });
    else
        when_quiet([this] { ask(); });
}

// Radio refuses to leave the band while the last of what was stopped is on the air.
void Borrow::when_quiet(std::function<void()> fn) {
    when_quiet_ = std::move(fn);
    if (!state_.value("sending", json()).is_null() || state_.value("on_air", false)) return;
    std::exchange(when_quiet_, {})();
}

void Borrow::ask() {
    has_ = there_ = false;
    radio_.listen("borrow",
                  {{"why", "digital"},
                   {"speaker", true},
                   {"touch", wanted_.only_listens ? "end" : "share"},
                   {"no_sending", wanted_.only_listens}},
                  [this, turn = ++turn_](const Answer& a) {
                      if (turn != turn_) return;
                      if (!a.ok) return lose(a.error);
                      has_ = true;
                      // Not before: without the borrow it would be the person's own dial that turns.
                      set_up({});
                  });
}

// Only what differs, so that what a person has changed meanwhile stays: the filter, or NR switched on again.
void Borrow::set_up(const Wanted& before) {
    const bool all = before.hz == 0;
    const auto told = [this, turn = turn_](const Answer& a) {
        if (turn == turn_ && !a.ok) lose(a.error);
    };
    // Always, as a person may have turned the dial since.
    there_ = false;
    radio_.listen("tune", {{"hz", wanted_.hz}, {"mode", wanted_.mode}},
                  [this, told, turn = turn_, tuned = ++tuned_](const Answer& a) {
                      told(a);
                      if (turn != turn_ || !a.ok || tuned != tuned_) return;
                      there_ = true;
                      arrived_();
                  });
    if (all || before.low_hz != wanted_.low_hz || before.high_hz != wanted_.high_hz ||
        before.mode != wanted_.mode)
        radio_.listen("filter", {{"low_hz", wanted_.low_hz}, {"high_hz", wanted_.high_hz}}, told);
    if (all)
        radio_.listen("receive", {{"radio.nr", false}, {"radio.nb", false}, {"radio.notch", false}}, told);
}

void Borrow::give_back() {
    if (!std::exchange(wants_, false)) return;
    ++turn_;
    has_ = there_ = false;
    if (state_.is_object())
        when_quiet([this] { radio_.listen("give_back", json::object(), [](const Answer&) {}); });
}

void Borrow::lose(const std::string& why) {
    if (!std::exchange(wants_, false)) return;
    ++turn_;
    there_ = false;
    if (std::exchange(has_, false)) radio_.listen("give_back", json::object(), [](const Answer&) {});
    lost_(why);
}

void Borrow::radio_says(const json& state) {
    const bool was_there = state_.is_object();
    state_ = state;
    if (!state.is_object()) {
        when_quiet_ = {};
        has_ = there_ = false;
    }
    if (when_quiet_) when_quiet(std::exchange(when_quiet_, {}));
    if (!wants_ || !state.is_object()) return;
    if (!was_there) return when_quiet([this] { ask(); });  // Radio has restarted, and knows nothing of us
    const json by = state.value("borrowed", json());
    if (has_ && (!by.is_object() || by.value("by", "") != "digital")) {
        has_ = false;
        lose("Somebody took the radio back.");
    }
}
}  // namespace ox::digital
