// From a press to the end of the last turn, and everything that ends it before.
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

#include "common/mcp.hpp"
#include "digital.hpp"

namespace ox::digital {
namespace {
constexpr double web_limit_s = 175;  // Radio ends what a web page sends after 3 minutes
}

std::optional<std::string> Digital::why_not_send() const {
    if (!open_ || open_->by != "person") return "Open Digital modes first.";
    if (!open_->mode->sender) return open_->mode->label + " can only be received.";
    if (!radio_state_.is_object()) return "The radio isn't ready yet.";
    if (const json no = radio_state_.value("can_send", json()); no.is_string()) return no.get<std::string>();
    if (in_another_mode()) return "Choose a digital mode first.";
    if (open_->kind->turn_s && !clock_.is_set())
        return "The clock isn't set. It's in Settings, System, Clock.";
    if (me().call.empty()) return "Add your callsign first, in Settings, System.";
    if (open_->mode->needs_grid && me().grid.empty())
        return "Choose your town first, in Settings, System, Grid square.";
    return {};
}

// Tones go out weak and bent in the voice modes, as the radio chip works on them there.
bool Digital::in_another_mode() const {
    return borrow_.is_there() && radio_state_.value("mode", "") != radio_mode(*open_->mode, open_->hz);
}

// Whatever ends what a person has begun, apart from what Radio ends by itself.
void Digital::check_who_sends() {
    if (!radio_state_.is_object()) return stop();
    const json sending = radio_state_.value("sending", json());
    if (!sending.is_null() && !on_air_.ours(sending)) return stop();  // somebody talks
    if (in_another_mode()) return stop("Choose a digital mode first.");
    if (const auto why = why_not_send(); why && !on_air_.on_air()) stop(*why);
}

double Digital::watts() const {
    const Mode& m = *open_->mode;
    const double kept = kept_.get("watts", m.own_watts ? m.name : "digital", m.watts);
    return std::clamp(kept, 0.1, settings_.get("transmit.digital_max_watts", 5.0));
}

void Digital::set_watts(double watts) {
    if (!open_ || !open_->mode->sender) throw Refused("Open a mode that sends first.");
    if (!(watts >= 0.1 && watts <= 8)) throw Refused("The power goes from 0.1 to 8 W.");
    kept_.set("watts", open_->mode->own_watts ? open_->mode->name : "digital", watts);
    changed();
}

void Digital::asked_by(const json& args, const Caller& caller) {
    not_from_mcp(caller);
    if (const auto why = why_not_send()) throw Refused(*why);
    asker_.is(args, caller);
    changed();
}

void Digital::send(const Message& message, double turn_begins) {
    if (!asker_.anybody() || !sender_) throw std::logic_error("send() without asked_by()");
    drop();
    turn_begins_ = turn_begins;
    making_ = true;
    sender_->make(
        message,
        [this, n = message_](std::vector<Wave> waves) {
            if (n == message_) ready(std::move(waves));
        },
        [this, n = message_](const std::string& why) {
            if (n == message_) stop(why);
        });
    changed();
}

void Digital::ready(std::vector<Wave> waves) {
    making_ = false;
    if (waves.empty()) return stop("There is nothing to send.");
    if (asker_.user() == "ox62-web" || !asker_.name().empty())
        for (const Wave& w : waves)
            if (static_cast<double>(w.samples.size()) / rate > web_limit_s)
                return stop("This takes longer than the 3 minutes that the web page can send.");
    waves_ = std::move(waves);
    part_ = 0;
    go();
}

void Digital::go() {
    // Until Radio has said that it's there, it would go out on the person's own frequency. arrived() goes on.
    if (!borrow_.is_there()) return;
    Going g;
    g.sound = std::move(waves_[part_].samples);
    length_ = g.sound.size();
    if (turn_begins_ > 0) {
        const double begins = turn_begins_ + static_cast<double>(part_) * open_->kind->turn_s;
        g.at = begins + open_->kind->starts_s;
        g.latest = begins + open_->kind->late_s;
    }
    if (open_->mark_hz > 0) {
        const auto off = static_cast<int>(std::lround(open_->mark_hz - sent_mark_hz));
        g.shift_hz = lsb_ ? -off : off;
    }
    g.watts = watts();
    on_air_.send(std::move(g));
    changed();
}

void Digital::began() {
    for (const auto& p : parts_) p->sending(waves_[part_]);
    if (!ticking_) ticking_ = loop().every(Millis(500), [this] { changed(); });
    changed();
}

void Digital::ended(End how, const std::string& why) {
    if (how == End::stopped) return stop(why);
    if (how == End::whole && ++part_ < waves_.size()) return go();
    drop();
    for (const auto& p : parts_) p->sent(how == End::whole);
    let_go_of_asker();
    changed();
}

// What is going out, or about to. Whoever armed it isn't told.
void Digital::drop() {
    ++message_;
    making_ = false;
    waves_.clear();
    part_ = 0;
    on_air_.stop();
    loop().cancel(std::exchange(ticking_, 0));
}

void Digital::silence() {
    drop();
    let_go_of_asker();
    changed();
}

void Digital::let_go_of_asker() {
    if (sending()) return;
    for (const auto& p : parts_)
        if (p->armed()) return;
    asker_.nobody();
}

void Digital::stop(const std::string& why) {
    drop();
    asker_.nobody();
    for (const auto& p : parts_) p->stopped();
    if (!why.empty()) tell(why, "warn");
    changed();
}
}  // namespace ox::digital
