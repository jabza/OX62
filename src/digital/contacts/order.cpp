// Some of the order of a contact, and that a late RR73 still counts, as in OpenX6X00 (LGPL-2.1-or-later):
// src/ft8/qso.cpp.
#include "order.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace ox::digital::contacts {
namespace {
constexpr int most_turns = most_tries + 2;  // for one message, when it comes too late for some of them
constexpr double call_limit_s = 6 * 60;
constexpr double untouched_limit_s = 30 * 60;
constexpr double tried_limit_s = 30 * 60;
constexpr double day_s = 24 * 60 * 60;
constexpr double to_make_it_s = 0.6;  // the sound of a message, and the radio's way to sending
constexpr int asks_again_turns = 4;   // for our last message

const Said* first_to(const Heard& h, const std::string& us) {
    for (const Said& s : h.said)
        if (!s.from.empty() && same_station(s.to, us) && !same_station(s.from, us)) return &s;
    return nullptr;
}
}  // namespace

std::string step_name(Step step) {
    switch (step) {
        case Step::call:
            return "call";
        case Step::report:
            return "report";
        case Step::r_report:
            return "r_report";
        case Step::confirmation:
            return "confirmation";
        case Step::goodbye:
            break;
    }
    return "goodbye";
}

// ---- What happens

void Order::turn(double now) {
    const double s = rules_.turn_s, begins = turn_at(now, s).begins;
    if (begins < last_turn_ - s) {  // the clock was set back
        last_turn_ = 0;
        over_.clear();
    }
    // Or what ends after some minutes would go on for the hours that the clock was ahead.
    touched_ = std::min(touched_, now);
    calling_since_ = std::min(calling_since_, now);
    std::erase_if(fresh_, [&](const Fresh& f) { return f.message.time < begins - 4 * s; });
    if (begins >= over_until_) over_.clear();

    const bool tried_all = now_ && !out_ && (now_->tries >= most_tries || now_->turns >= most_turns);
    // The turn after theirs passes too, as a weak answer takes a while to read.
    if (tried_all && begins >= last_turn_ + 3 * s)
        without_luck("No answer from " + now_->call + ". Not saved.", now);
    if (calling_ && !now_ && !out_ && begins >= calling_since_ + call_limit_s + 2 * s) {
        calling_ = false;
        words_.push_back("Nobody answered in 6 minutes. Press Call CQ to go on.");
    }
    nobody_there(now);
}

// A contact that has begun goes on to its end.
void Order::nobody_there(double now) {
    if (!auto_ || (now_ && !only_picked()) || now - touched_ < untouched_limit_s) return;
    stopped();
    words_.push_back("Auto is off, because nobody has touched the radio for 30 minutes.");
}

void Order::heard(const Heard& h, double now) {
    fresh_.push_back({h, now > latest_change(h.time + rules_.turn_s)});
    if (const Said* s = first_to(h, rules_.me.call)) {
        if (now_ && !only_picked() && same_station(now_->call, s->from))
            from_contact(*s, h, now);
        else if (const auto b = before_.find(base_call(s->from)); b != before_.end())
            from_before(b->second, *s, h, now);
        return;
    }
    if (!now_ || !now_->by_auto || h.time <= now_->heard) return;
    for (const Said& s : h.said)
        if (same_station(s.from, now_->call) && is_callsign(s.to)) {  // they answer somebody else
            put_away();
            out_.reset();
            return;
        }
}

void Order::began(double now) {
    if (!out_) return;
    out_->on_air = true;
    if (!now_ || !same_station(now_->call, out_->to)) return;
    Contact& c = *now_;
    c.on_air = true;
    if (!c.began) c.began = now;
    if (out_->step == Step::report || out_->step == Step::r_report) c.sent_db = out_->db;
    worked_one_ = true;
    if (!c.pressed && !auto_) calling_ = false;  // one press of Call CQ is one contact
}

void Order::sent(bool whole, double now) {
    if (!out_) return;
    const Out out = *std::exchange(out_, {});
    last_turn_ = out.sending.turn;
    if (!now_ || !same_station(now_->call, out.to) || now_->step != out.step) return;
    ++now_->turns;
    if (!whole) return;
    ++now_->tries;
    if (out.step == Step::confirmation || out.step == Step::goodbye) finished(now);
}

// ---- What a person does

std::optional<std::string> Order::answer(const Heard& h, const std::string& call, double now) {
    touched_ = now;
    if (now_ && same_station(now_->call, call)) {
        now_->pressed = true;
        now_->by_auto = false;
        if (!auto_) calling_ = false;
        if (now_->tries >= most_tries) now_->tries = now_->turns = 0;
        return {};
    }
    if (!can_talk(rules_.me.call, call))
        return "A message has no room for both your callsign and " + call + ".";
    const Said* s = first_to(h, rules_.me.call);
    if (s && s->what == Says::goodbye) return call + " said 73, so that contact is over.";

    put_away();
    out_.reset();
    over_.clear();
    if (!auto_) calling_ = false;
    const auto b = before_.find(base_call(call));
    if (b != before_.end() && h.time <= b->second.heard) {
        // They have said nothing since we stopped, so it goes on from there.
        now_ = b->second;
        now_->tries = now_->turns = 0;
        now_->by_auto = now_->on_air = false;
    } else {
        now_ = begin_with(call, s ? s->what : Says::cq);
        Said last;
        if (s) last = *s;
        if (!s && !h.said.empty()) last.grid = h.said.front().grid;
        take_in(*now_, last, h, now);
    }
    now_->pressed = true;
    return {};
}

void Order::call_cq(double now) {
    touched_ = calling_since_ = now;
    if (calling_ && !now_) return;
    put_away();
    out_.reset();
    over_.clear();
    calling_ = true;
    worked_one_ = false;
    cq_even_ = even(next_turn(now));
}

void Order::set_auto(bool on, double now) {
    touched_ = now;
    auto_ = on;
    if (on) return;
    if (only_picked()) now_.reset();
    if (now_ || worked_one_) calling_ = false;  // it only went on because of Auto
    if (!now_ && out_ && !out_->on_air) out_.reset();
}

void Order::stopped() {
    put_away();
    out_.reset();
    over_.clear();
    calling_ = auto_ = false;
}

// ---- A contact

void Order::from_contact(const Said& s, const Heard& h, double now) {
    take_in(*now_, s, h, now);
    if (s.what != Says::goodbye) return;
    if (!now_->saved) return without_luck(now_->call + " ended the contact early. Not saved.", now);
    // They have everything, so there is nothing left to say.
    if (out_ && !out_->on_air) out_.reset();
    finished(now);
    over_.clear();
}

void Order::from_before(Contact& c, const Said& s, const Heard& h, double now) {
    if (over_ == base_call(c.call)) {
        const bool again = (c.step == Step::confirmation && s.what == Says::r_report) ||
                           (c.step == Step::goodbye && s.what == Says::confirmation);
        if (s.what == Says::goodbye) over_.clear();
        if (again && c.tries < most_tries && (!now_ || only_picked())) {
            c.heard = h.time;
            now_ = c;
            return;
        }
    }
    if (c.saved) return;
    if (s.what == Says::call) c.received_db.reset();  // they begin anew
    take_in(c, s, h, now);
}

// What they say decides what we say next, and may be all that was missing.
void Order::take_in(Contact& c, const Said& s, const Heard& h, double now) {
    c.heard = h.time;
    c.they_even = even(h.time);
    c.db = std::clamp(h.db, -30, 49);
    if (!s.grid.empty()) c.grid = s.grid;
    if (!c.saved && (s.what == Says::report || s.what == Says::r_report)) c.received_db = s.db;

    Step next = c.step;
    if (s.what == Says::call && !c.saved) next = c.received_db ? Step::r_report : Step::report;
    if (s.what == Says::report && !c.saved) next = Step::r_report;
    if (s.what == Says::r_report) next = c.sent_db ? Step::confirmation : Step::r_report;
    if (s.what == Says::confirmation && c.done()) next = Step::goodbye;
    if (next != c.step) {
        c.step = next;
        c.tries = c.turns = 0;
    }
    const bool confirms = s.what == Says::r_report || s.what == Says::confirmation || s.what == Says::goodbye;
    if (confirms && c.done() && !c.saved) save(c, now);
}

void Order::save(Contact& c, double now) {
    c.saved = true;
    tried_.erase(base_call(c.call));
    saved_.push_back({c.call, c.grid, *c.sent_db, *c.received_db, c.began ? c.began : now, now});
}

// Our last message is out. Until a few turns later they may ask for it again.
void Order::finished(double now) {
    over_ = base_call(now_->call);
    over_until_ = last_turn_ + (asks_again_turns + 1) * rules_.turn_s;
    calling_since_ = now;
    put_away();
}

void Order::without_luck(const std::string& words, double now) {
    if (!now_->saved) {
        words_.push_back(words);
        tried_[base_call(now_->call)] = now;
    }
    calling_since_ = now;
    put_away();
    out_.reset();
}

void Order::put_away() {
    if (now_ && (now_->on_air || now_->sent_db)) before_[base_call(now_->call)] = *now_;
    now_.reset();
}

// The same report goes to them until a contact is saved, and one that was saved goes on only when they ask
// for its last message.
Contact Order::begin_with(const std::string& call, Says last) const {
    Contact c;
    c.call = call;
    const auto b = before_.find(base_call(call));
    if (b == before_.end()) return c;
    const Contact& old = b->second;
    const bool goes_on = last == Says::r_report || last == Says::confirmation;
    if (old.saved && !goes_on) return c;
    c.grid = old.grid;
    c.sent_db = old.sent_db;
    c.received_db = old.received_db;
    if (!goes_on) return c;
    c.began = old.began;
    c.step = old.step;
    c.saved = old.saved;
    return c;
}

// ---- What goes out next

std::optional<Sending> Order::plan(double now) {
    if (out_ && now > latest_change(out_->sending.turn)) return out_->sending;
    nobody_there(now);  // a contact can end in the middle of a turn
    const double turn = next_turn(now);
    if (!now_ || only_picked()) pick(turn, now);
    const std::optional<Out> n = next(turn);
    if (!n || !out_ || n->sending != out_->sending) out_ = n;
    if (!out_) return {};
    return out_->sending;
}

std::optional<Order::Out> Order::next(double turn) const {
    const auto with = [&](bool in_even) { return even(turn) == in_even ? turn : turn + rules_.turn_s; };
    if (now_) {
        if (now_->tries >= most_tries || now_->turns >= most_turns) return {};
        return Out{
            {message(), with(!now_->they_even)}, now_->call, now_->step, now_->sent_db.value_or(now_->db)};
    }
    if (!calling_ || with(cq_even_) >= calling_since_ + call_limit_s) return {};
    Out cq_out;
    cq_out.sending = {cq(rules_.me.call, rules_.me.grid), with(cq_even_)};
    return cq_out;
}

std::string Order::message() const {
    const Contact& c = *now_;
    const std::string report = report_text(c.sent_db.value_or(c.db));
    std::string last;
    switch (c.step) {
        case Step::call:
            last = rules_.me.grid.substr(0, 4);
            break;
        case Step::report:
            last = report;
            break;
        case Step::r_report:
            last = "R" + report;
            break;
        case Step::confirmation:
            last = "RR73";
            break;
        case Step::goodbye:
            last = "73";
            break;
    }
    return to_them(c.call, rules_.me.call, last);
}

// The next one that a message can still go out in.
double Order::next_turn(double now) const {
    const double s = rules_.turn_s;
    double turn = turn_at(now, s).begins;
    if (now > turn + rules_.late_s) turn += s;
    return turn < last_turn_ + s / 2 ? turn + s : turn;
}

// Up to here another message can take the place of one that was planned for this turn.
double Order::latest_change(double turn) const {
    return turn + std::max(0.0, rules_.late_s - to_make_it_s);
}

// ---- Who is next

// Callers first, then CQs. In both, new countries first, then the strongest.
void Order::pick(double turn, double now) {
    now_.reset();
    if (!calling_ && !auto_) return;
    using Rank = std::tuple<bool, bool, int>;
    std::optional<Rank> best;
    const Fresh* message = nullptr;
    const Said* who = nullptr;
    for (const Fresh& f : fresh_) {
        const Said* s = worth_answering(f, turn, now);
        if (!s) continue;
        const auto known = knows_(s->from);
        const Rank rank{!s->to.empty(), known && known->new_country, f.message.db};
        if (best && rank <= *best) continue;
        best = rank;
        message = &f;
        who = s;
    }
    if (!who) return;
    now_ = begin_with(who->from, who->what);
    now_->by_auto = auto_;
    take_in(*now_, *who, message->message, now);
}

const Said* Order::worth_answering(const Fresh& f, double turn, double now) const {
    const auto turns = std::lround((turn - f.message.time) / rules_.turn_s);
    for (const Said& s : f.message.said) {
        // What was read too late for the next turn is still there for the one after, if they say nothing new.
        if (turns != 1 && !(turns == 3 && f.late && !spoke_since(s.from, f.message.time))) return nullptr;
        const bool calls_us =
            ours(s.to) && (s.what == Says::call || s.what == Says::report || s.what == Says::r_report);
        const bool calls_all = s.what == Says::cq && auto_ && !calling_;
        if (s.from.empty() || ours(s.from) || !can_talk(rules_.me.call, s.from)) continue;
        if (!calls_us && !calls_all) continue;
        const auto known = knows_(s.from);
        if (auto_ && (!known || left_alone(s.from, *known, now))) continue;
        if (calls_all) {
            const auto b = before_.find(base_call(s.from));
            if (known->contacted || (b != before_.end() && b->second.saved)) continue;
            if (!is_for_us(s.only_to, known->continent, rules_.home)) continue;
        }
        return &s;
    }
    return nullptr;
}

bool Order::left_alone(const std::string& call, const Known& known, double now) const {
    const std::string base = base_call(call);
    const auto tried = tried_.find(base);
    if (tried != tried_.end() && now - tried->second < tried_limit_s) return true;
    const auto b = before_.find(base);
    const bool today = b != before_.end() && b->second.saved &&
                       std::floor(b->second.heard / day_s) == std::floor(now / day_s);
    return today || known.contacted_today;
}

bool Order::spoke_since(const std::string& call, double time) const {
    for (const Fresh& f : fresh_)
        for (const Said& s : f.message.said)
            if (f.message.time > time && same_station(s.from, call)) return true;
    return false;
}
}  // namespace ox::digital::contacts
