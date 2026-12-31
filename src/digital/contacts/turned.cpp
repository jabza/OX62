#include "turned.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "common/mcp.hpp"

namespace ox::digital::contacts {
namespace {
constexpr Millis together(50);  // the messages of a turn, for those who follow the list

bool has_turns(const Mode& mode) {
    constexpr std::array names{"ft8", "ft4", "ft2"};
    return std::count(names.begin(), names.end(), mode.name);
}
}  // namespace

Turned::Turned(Digital& digital, People& people, Logging& logging)
    : digital_(digital), people_(people), logging_(logging) {
    Service& s = digital.service();
    s.look("rows", [this](const json&, const Caller&) {
        const Me me = digital_.me();
        return is_open()
                   ? rows_.look([this](const std::string& c) { return people_.find(c); }, me.call, me.grid)
                   : json::array();
    });
    s.look("exchange", [this](const json&, const Caller&) { return exchange(); });
    s.send("answer", [this](const json& a, const Caller& c) -> json {
        pressed(a, c, [&] { answer(a.at("id").get<int64_t>()); });
        return nullptr;
    });
    s.send("auto", [this](const json& a, const Caller& c) -> json {
        set_auto(a, c);
        return nullptr;
    });
    s.change("touched", [this](const json&, const Caller& c) -> json {
        not_from_mcp(c);
        if (order_) order_->touched(now());
        return nullptr;
    });
}

// Also when the radio went somewhere else: nobody who was here is there, and nothing goes on by itself.
void Turned::opened() {
    order_.reset();
    given_.reset();
    asked_ = false;
    rows_.clear();
    const Open& o = *digital_.open_now();
    if (has_turns(*o.mode)) {
        const Me me = digital_.me();
        people_.here(o.band, o.mode->label);
        people_.me(me.call);
        order_.emplace(
            Rules{me, people_.home(), o.kind->turn_s, o.kind->late_s},
            [this](const std::string& call) { return people_.all_of(call); }, tried_);
    }
    talking_to_.clear();
    rows_changed();
    digital_.service().changed("exchange");
}

void Turned::turn() {
    order_->turn(now());
    rows_.drop_old(now());
    act();
}

void Turned::read(const Row& row) {
    const Open& o = *digital_.open_now();
    const std::string me = digital_.me().call;
    const Rows::Entry& e = rows_.add(row, me);
    const std::string from = e.said.from;
    if (!from.empty() && !same_station(from, me)) {
        people_.want(from);
        json heard{{"call", from},
                   {"hz", o.hz + std::lround(row.hz)},
                   {"mode", o.mode->label},
                   {"snr", e.message.db},
                   {"time", static_cast<int64_t>(row.time)}};
        if (!e.said.grid.empty()) heard["grid"] = e.said.grid;
        logging_.heard(std::move(heard));
    }
    order_->heard(e.message, now());
    rows_changed();
    act();
}

void Turned::sending(const Wave& wave) {
    if (!given_) return;
    rows_.add_ours(wave.text, given_->turn, digital_.open_now()->mark_hz);
    order_->began(now());
    rows_changed();
    act();
}

void Turned::sent(bool whole) {
    given_.reset();
    order_->sent(whole, now());
    act();
}

void Turned::stopped() {
    order_->stopped();
    given_.reset();
    asked_ = false;
    act();
}

std::optional<bool> Turned::automatic() const {
    if (!order_) return {};
    return order_->is_auto();
}

void Turned::more_is_known() {
    rows_changed();
    if (!order_) return;
    order_->at_home(people_.home());
    act();
}

// ---- What a person does

void Turned::pressed(const json& args, const Caller& caller, const std::function<void()>& what) {
    digital_.asked_by(args, caller);
    asked_ = true;
    try {
        if (!order_) throw Refused("This is for FT8, FT4 and FT2.");
        what();
    } catch (...) {
        act();
        throw;
    }
    act();
}

void Turned::answer(int64_t id) {
    const Rows::Entry* e = rows_.find(id);
    if (!e) throw Refused("That message isn't in the list any more.");
    const std::string me = digital_.me().call;
    if (e->yours || same_station(e->said.from, me)) return;
    if (e->said.from.empty()) throw Refused("There's no callsign to answer in that message.");
    const Rows::Choice c = rows_.choice(*e, me);
    if (const auto no = order_->answer(c.message, c.call, now())) throw Refused(*no);
}

void Turned::call_cq(const json& args, const Caller& caller) {
    pressed(args, caller, [this] { order_->call_cq(now()); });
}

void Turned::set_auto(const json& args, const Caller& caller) {
    if (args.at("on").get<bool>()) return pressed(args, caller, [this] { order_->set_auto(true, now()); });
    // Anybody but MCP may turn it off, whoever turned it on.
    not_from_mcp(caller);
    if (!order_) return;
    order_->set_auto(false, now());
    act();
}

// ---- What comes of it

void Turned::act() {
    if (!order_) {
        if (std::exchange(asked_, false)) digital_.silence();
        return;
    }
    const auto next = order_->plan(now());
    for (const Saved& s : order_->take_saved()) save(s);
    for (const std::string& words : order_->take_words()) digital_.tell(words);

    const Contact* c = order_->contact();
    const std::string partner = c ? c->call : "";
    if (partner != talking_to_) digital_.talking_to(talking_to_ = partner);
    digital_.service().changed("exchange", exchange());
    digital_.changed();

    const bool over = asked_ && !order_->armed();
    if (next == given_ && !over) return;
    given_ = next;
    if (next) return digital_.send({next->text, ""}, next->turn);
    if (over) asked_ = false;
    digital_.silence();
}

void Turned::save(const Saved& s) {
    const Open& o = *digital_.open_now();
    json contact{{"call", s.call},
                 {"at", static_cast<int64_t>(s.began)},
                 {"at_off", static_cast<int64_t>(s.ended)},
                 {"hz", o.hz + std::lround(o.mark_hz)},
                 {"mode", o.mode->label},
                 {"rst_sent", report_text(s.sent_db)},
                 {"rst_rcvd", report_text(s.received_db)},
                 {"tx_pwr", digital_.watts()}};
    if (!s.grid.empty()) contact["gridsquare"] = s.grid;
    logging_.add(std::move(contact),
                 {[this, call = s.call](int64_t) { digital_.tell(call + " saved to Contacts."); },
                  [this, call = s.call](const std::string& why) {
                      digital_.tell("The contact with " + call + " wasn't saved. " + why, "warn");
                  }});
}

json Turned::exchange() const {
    const Contact* c = order_ ? order_->contact() : nullptr;
    if (!c) return nullptr;
    const auto known = [](const std::optional<int>& db) { return db ? json(*db) : json(); };
    const int number = order_->sending_now() ? c->tries + 1 : std::max(1, c->tries);
    return {{"call", c->call},     {"step", step_name(c->step)},   {"try", std::min(number, most_tries)},
            {"tries", most_tries}, {"sent_db", known(c->sent_db)}, {"received_db", known(c->received_db)}};
}

void Turned::rows_changed() {
    if (telling_) return;
    telling_ = digital_.loop().after(together, [this] {
        telling_ = 0;
        digital_.service().changed("rows");
    });
}
}  // namespace ox::digital::contacts
