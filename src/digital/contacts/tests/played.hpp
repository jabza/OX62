#pragma once
// An evening at the radio without a radio: the clock, what the frame does with what is to be sent, and a
// Logbook. It passes in as little time as the computer needs for it.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include "digital/contacts/order.hpp"

namespace ox::digital::contacts {
struct Sent {
    double turn, time;  // when it began
    std::string text;
    bool whole = false;
};

// One after the other, to compare and to print.
inline std::string joined(const std::vector<std::string>& texts) {
    std::string all;
    for (const std::string& t : texts) all += (all.empty() ? "" : " | ") + t;
    return all;
}

inline Known somebody_in(const std::string& continent, bool new_country = false) {
    Known k;
    k.country = k.continent = continent;
    k.new_country = new_country;
    return k;
}

class Played {
public:
    explicit Played(Rules r = usual(), double starts = 1'800'000'000)
        : rules(std::move(r)),
          now(starts),
          order(rules, [this](const std::string& c) { return know(c); }, tried) {}
    static Rules usual() {
        Rules r;
        r.me = {"Q0ABC", "IO91WM", ""};
        r.home = {"EU", "Q0"};
        return r;
    }

    std::optional<Known> know(const std::string& call) const {
        const auto k = known.find(call);
        return k == known.end() ? somebody_in("EU") : k->second;
    }

    double turn() const { return turn_at(now, rules.turn_s).begins; }

    // Time passes, with all that begins and ends in it.
    void until(double time) {
        for (;;) {
            double next = turn() + rules.turn_s;
            if (on_air)
                next = std::min(next, ends);
            else if (given)
                next = std::min(next, std::max(now, begins));
            if (next > time) break;
            now = next;
            if (on_air && now >= ends) {
                on_air = false;
                air.back().whole = true;
                given.reset();
                order.sent(true, now);
            } else if (!on_air && given && now >= begins) {
                on_air = true;
                air.push_back({given->turn, now, given->text});
                order.began(now);
            } else {
                order.turn(now);
            }
            act();
        }
        now = time;
    }
    void turns(int n) { until(turn() + n * rules.turn_s); }

    // Read at this moment, out of the turn before unless another is given.
    void hear(const std::string& text, int db = -10, double begun = 0) {
        order.heard({begun ? begun : turn() - rules.turn_s, db, said(text)}, now);
        act();
    }
    std::string answer(const std::string& text, const std::string& call, int db = -10) {
        const auto no = order.answer({turn() - rules.turn_s, db, said(text)}, call, now);
        act();
        return no.value_or("");
    }
    void call_cq() {
        order.call_cq(now);
        act();
    }
    void set_auto(bool on) {
        order.set_auto(on, now);
        act();
    }
    void stop() {
        order.stopped();
        cut();
        act();
    }

    // What the frame does: what is given takes the place of what goes out, and what is too late doesn't go.
    void act() {
        for (const Saved& s : order.take_saved()) {
            saved.push_back(s);
            known.try_emplace(s.call, *know(s.call)).first->second.contacted = true;
            known[s.call].contacted_today = true;
        }
        for (const std::string& w : order.take_words()) words.push_back(w);
        const auto next = order.plan(now);
        if (next == given) return;
        cut();
        given = next;
        if (!given) return;
        const double takes = 0.1;  // to make the sound
        begins = std::max(given->turn + starts_s * rules.turn_s / 15, now + takes);
        ends = given->turn + 0.88 * rules.turn_s;
        if (begins > given->turn + rules.late_s) {
            given.reset();
            order.sent(false, now);
            act();
        }
    }
    void cut() {
        on_air = false;
        given.reset();
    }

    std::string texts() const {
        std::vector<std::string> all;
        for (const Sent& s : air) all.push_back(s.text);
        return joined(all);
    }
    static constexpr double starts_s = 0.5;
    Rules rules;
    double now;
    Order::Tried tried;
    std::map<std::string, Known> known;
    Order order;
    std::optional<Sending> given;
    bool on_air = false;
    double begins = 0, ends = 0;
    std::vector<Sent> air;
    std::vector<Saved> saved;
    std::vector<std::string> words;
};
}  // namespace ox::digital::contacts
