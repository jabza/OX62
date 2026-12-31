#pragma once
// The order of a contact in FT8, FT4 and FT2, Call CQ and Auto: what is sent, in which turn, and what is
// saved. It only knows what was heard, what time it is and what a person pressed, so a test can play a whole
// evening in a moment.
//
// After anything that happens, plan() says what goes out next.
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "callsign.hpp"
#include "digital/modes.hpp"
#include "known.hpp"
#include "turn_text.hpp"

namespace ox::digital::contacts {
constexpr int most_tries = 6;

// A message as it was read.
struct Heard {
    double time = 0;  // when its turn began
    int db = 0;
    std::vector<Said> said;
};

struct Sending {
    std::string text;
    double turn = 0;  // when the turn begins that it's for
    bool operator==(const Sending&) const = default;
};

// What our next message to them is.
enum class Step { call, report, r_report, confirmation, goodbye };
std::string step_name(Step step);

struct Contact {
    std::string call, grid;
    Step step = Step::call;
    int tries = 0;               // how often this step's message went out
    int turns = 0;               // and how many turns it took, with those it came too late for
    int db = 0;                  // how strongly we hear them
    bool they_even = false;      // they have the even turns
    std::optional<int> sent_db;  // the report they got. It stays the same however often it's sent
    std::optional<int> received_db;
    double began = 0;      // when the first message to them went out, 0 before that
    double heard = 0;      // the turn of their last message to us
    bool pressed = false;  // a person chose them
    bool by_auto = false;
    bool on_air = false;  // something went out to them since they were chosen
    bool saved = false;
    bool done() const { return sent_db && received_db; }
};

struct Saved {
    std::string call, grid;
    int sent_db, received_db;
    double began, ended;
};

struct Rules {
    Me me;
    Home home;
    double turn_s = 15;
    double late_s = 1.5;  // up to here into a turn a message can still begin
};

class Order {
public:
    // Nothing when it isn't known yet. Tried is who didn't answer and when, and outlives this.
    using Knows = std::function<std::optional<Known>(const std::string& call)>;
    using Tried = std::map<std::string, double>;
    Order(Rules rules, Knows knows, Tried& tried)
        : rules_(std::move(rules)), knows_(std::move(knows)), tried_(tried) {}
    void at_home(const Home& home) { rules_.home = home; }

    // ---- What happens
    void turn(double now);  // one begins
    void heard(const Heard& message, double now);
    void began(double now);             // what was planned is on the air
    void sent(bool whole, double now);  // and it's out. false: it came too late for its turn

    // ---- What a person does
    // Works a contact with whoever sent this message to its end. When it can't, it says why.
    std::optional<std::string> answer(const Heard& message, const std::string& call, double now);
    void call_cq(double now);
    void set_auto(bool on, double now);
    void touched(double now) { touched_ = now; }
    void stopped();

    // ---- What comes of it
    std::optional<Sending> plan(double now);
    const Contact* contact() const { return now_ ? &*now_ : nullptr; }
    bool sending_now() const { return out_ && out_->on_air; }
    bool calling_cq() const { return calling_; }
    bool is_auto() const { return auto_; }
    bool armed() const { return now_ || calling_ || auto_ || !over_.empty(); }
    std::vector<Saved> take_saved() { return std::exchange(saved_, {}); }
    std::vector<std::string> take_words() { return std::exchange(words_, {}); }

private:
    struct Out {
        Sending sending;
        std::string to;  // empty: a CQ
        Step step = Step::call;
        int db = 0;  // the report in it
        bool on_air = false;
    };
    struct Fresh {
        Heard message;
        bool late;  // read too late to be answered in the next turn
    };

    double next_turn(double now) const;
    bool even(double turn) const { return Turn{turn, rules_.turn_s}.even(); }
    double latest_change(double turn) const;

    // To us, from who we're in contact with, or were.
    void from_contact(const Said& s, const Heard& h, double now);
    void from_before(Contact& c, const Said& s, const Heard& h, double now);
    void take_in(Contact& c, const Said& s, const Heard& h, double now);
    void save(Contact& c, double now);
    void finished(double now);
    void without_luck(const std::string& words, double now);
    void put_away();
    Contact begin_with(const std::string& call, Says last) const;

    // Chosen by the radio, and nothing has gone out yet: a better one may still take the place.
    bool only_picked() const { return now_ && !now_->pressed && !now_->on_air; }
    void pick(double turn, double now);
    const Said* worth_answering(const Fresh& f, double turn, double now) const;
    bool left_alone(const std::string& call, const Known& known, double now) const;
    bool spoke_since(const std::string& call, double time) const;
    bool ours(const std::string& call) const { return same_station(call, rules_.me.call); }
    std::optional<Out> next(double turn) const;
    std::string message() const;

    Rules rules_;
    Knows knows_;
    Tried& tried_;

    std::optional<Contact> now_;
    std::map<std::string, Contact> before_;  // by base callsign: everybody we sent something to
    std::string over_;                       // who may still ask for our last message once more
    double over_until_ = 0;
    bool calling_ = false, cq_even_ = false;
    bool worked_one_ = false;  // a contact, since Call CQ was pressed
    double calling_since_ = 0;
    bool auto_ = false;
    double touched_ = 0;

    std::deque<Fresh> fresh_;
    std::optional<Out> out_;
    double last_turn_ = 0;  // the last one that something was sent in, or came too late for
    std::vector<Saved> saved_;
    std::vector<std::string> words_;
};
}  // namespace ox::digital::contacts
