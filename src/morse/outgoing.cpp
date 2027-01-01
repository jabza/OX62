#include "outgoing.hpp"

#include <algorithm>
#include <utility>

namespace ox::morse {
namespace {
constexpr int hold_ms = 900;
constexpr Millis renew(300);
constexpr size_t last_letters = 2;
}  // namespace

Outgoing::Outgoing(Bus& bus, Told told) : loop_(bus.loop()), radio_(bus, "Radio"), told_(std::move(told)) {
    radio_.follow("morse", [this](const json& m) { follow(m); });
    radio_.follow("stopped", [this](const json& s) { stopped_ = s; });
}

// ---- Ours

void Outgoing::send(const std::string& text, const std::string& user, const std::string& name) {
    ours_ = text;
    busy_ = true;
    id_ = nullptr;
    radio_.send("morse", {{"text", text}, {"hold_ms", hold_ms}, {"user", user}, {"name", name}},
                [this, turn = ++turn_](const Answer& a) {
                    if (turn == turn_) return answered(a);
                    // Stopped before Radio had said which one it is.
                    if (a.ok) radio_.send("stop", {{"id", a.value.at("id")}}, [](const Answer&) {});
                });
}

void Outgoing::answered(const Answer& a) {
    if (!a.ok) return finish(false, a.error);
    id_ = a.value.at("id");
    holding_ = loop_.every(renew, [this] { hold(); });
}

void Outgoing::hold() {
    radio_.send("hold", {{"id", id_}}, [this, turn = turn_](const Answer& a) {
        if (turn == turn_ && !a.ok) finish(false, a.error);
    });
}

void Outgoing::stop() {
    if (!busy_) return;
    if (!id_.is_null()) radio_.send("stop", {{"id", id_}}, [](const Answer&) {});
    finish(false, "");
}

void Outgoing::finish(bool whole, const std::string& why) {
    busy_ = false;
    ++turn_;
    loop_.cancel(std::exchange(holding_, 0));
    told_.ended(whole, why);
}

// ---- What Radio keys

void Outgoing::radio_says(const json& state) {
    const json sending = state.is_object() ? state.value("sending", json()) : json();
    const bool morse = sending.is_object() && sending.value("why", "") == "morse";
    const json id = morse ? sending.value("id", json()) : json();
    if (id != keyed_) {
        if (!keyed_.is_null()) keyed_ended(state.is_object());
        keyed_ = id;
        text_.clear();
        done_ = 0;
        if (!id.is_null()) radio_.ask("morse");
    }
    if (busy_ && !state.is_object()) finish(false, "The radio restarted, so nothing more was sent.");
}

void Outgoing::follow(const json& m) {
    if (keyed_.is_null() || !m.is_object()) return;
    text_ = m.value("text", "");
    const size_t now = std::min(m.value("sent", "").size(), text_.size());
    if (now <= done_) return;
    const std::string letters = text_.substr(done_, now - done_);
    done_ = now;
    told_.out(letters);
}

void Outgoing::keyed_ended(bool radio_is_there) {
    const bool early = !radio_is_there || (stopped_.is_object() && stopped_.value("id", json()) == keyed_);
    const bool ours = is_ours(), by_us = !busy_ && keyed_ == id_;
    // Radio doesn't say that the last letter is out, only that it's over. Somebody else's may have been
    // stopped.
    if (ours) text_ = ours_;
    const size_t left = text_.size() - done_;
    if (!early && !by_us && left > 0 && (ours || left <= last_letters))
        told_.out(text_.substr(std::exchange(done_, text_.size())));
    told_.over();
    if (ours && radio_is_there) finish(!early, early ? stopped_.value("why", "") : "");
}
}  // namespace ox::morse
