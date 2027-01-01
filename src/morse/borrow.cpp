#include "borrow.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace ox::morse {
namespace {
constexpr int64_t from_the_edge_hz = 30'000;

bool in_morse(const json& state) {
    const std::string mode = state.value("mode", "");
    return mode == "cw" || mode == "cw-r";
}
}  // namespace

Borrow::Borrow(Bus& bus) : radio_(bus, "Radio") {
    radio_.follow("bands", [this](const json& b) {
        if (b.is_object()) may_send_ = b.value("may_send", json::array());
    });
}

void Borrow::for_practice(Told told) {
    take({{"why", "Practice"}, {"touch", "share"}, {"speaker", false}, {"no_sending", true}}, true,
         std::move(told));
}

void Borrow::take(json wanted, bool in_a_ham_band, Told told) {
    wanted_ = std::move(wanted);
    ham_band_ = in_a_ham_band;
    told_ = std::move(told);
    wants_ = true;
    asked_ = has_ = false;
    ++turn_;
    if (state_.is_object()) ask();  // else when Radio is there
}

// Radio lends nothing while somebody sends.
void Borrow::ask() {
    if (!state_.value("sending", json()).is_null()) return;
    asked_ = true;
    radio_.listen("borrow", wanted_, [this, turn = ++turn_](const Answer& a) {
        if (turn != turn_) return;
        if (!a.ok) return lose(a.error);
        has_ = true;
        set_up();
    });
}

// Where it is, when that will do.
void Borrow::set_up() {
    const json to = place();
    if (to.empty()) return told_.there();
    radio_.listen("tune", to, [this, turn = turn_](const Answer& a) {
        if (turn != turn_) return;
        a.ok ? told_.there() : lose(a.error);
    });
}

// Outside the ham bands the chip gives the key no tone.
json Borrow::place() const {
    const int64_t here = state_.value("hz", int64_t{0});
    int64_t to = here, away = INT64_MAX;
    for (const json& r : may_send_) {
        if (!ham_band_) break;
        const int64_t from = r.at("from_hz"), until = r.at("to_hz");
        const int64_t this_far = std::max({from - here, here - until, int64_t{0}});
        if (this_far >= away) continue;
        away = this_far;
        to = away ? from + std::min(from_the_edge_hz, (until - from) / 2) : here;
    }
    if (to == here && in_morse(state_)) return json::object();
    return {{"hz", to}, {"mode", in_morse(state_) ? state_.at("mode") : json("cw")}};
}

void Borrow::give_back(bool stay, bool alone) {
    if (!std::exchange(wants_, false)) return;
    ++turn_;
    has_ = false;
    if (std::exchange(asked_, false))
        radio_.listen("give_back", {{"stay", stay}, {"alone", alone}}, [](const Answer&) {});
}

void Borrow::lose(const std::string& why) {
    give_back(false, true);
    told_.lost(why);
}

void Borrow::radio_says(const json& state) {
    state_ = state;
    if (!wants_) return;
    if (!state.is_object()) {
        ++turn_;
        asked_ = has_ = false;
        return;
    }
    if (!asked_) return ask();
    const json by = state.value("borrowed", json());
    if (has_ && (!by.is_object() || by.value("by", "") != "morse")) lose("Somebody took the radio back.");
}
}  // namespace ox::morse
