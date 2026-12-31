// Whole evenings with made-up stations that don't behave: they answer late, twice, wrongly or somebody else,
// go away, have long callsigns, and call two at a time. And a person who presses this and that. After each
// evening the log of what was heard, pressed, sent and saved is read again by rules of its own, which know
// nothing of how the order of a contact is written.
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>

#include "check.hpp"
#include "digital/contacts/rows.hpp"
#include "played.hpp"

using namespace ox::digital::contacts;

namespace {
using Random = std::mt19937;
bool chance(Random& r, double p) {
    return std::uniform_real_distribution<>(0, 1)(r) < p;
}
int between(Random& r, int low, int high) {
    return std::uniform_int_distribution<>(low, high)(r);
}
double between(Random& r, double low, double high) {
    return std::uniform_real_distribution<>(low, high)(r);
}
template <class T>
const T& one_of(Random& r, const std::vector<T>& all) {
    return all[static_cast<size_t>(between(r, 0, static_cast<int>(all.size()) - 1))];
}

// ---- The others

struct Station {
    std::string call, grid, continent;
    bool even;
    int db;                      // how strongly we hear them
    double hears_us, read;       // how often a message gets through, in each direction
    double strays, wrong, slow;  // how often they answer somebody else, send the wrong thing, or miss a turn
    std::string says;            // what they send in their turns, empty for nothing
    int left = 0;                // for so many turns more
};

const std::vector<std::string> calls{"Q1AAA", "Q2BBB", "Q3CCC", "Q4DDD",     "Q5EEE",   "Q6FFF", "Q7GGG",
                                     "Q8HHH", "Q9XYZ", "Q1ZZZ", "PJ4/Q9KKK", "Q3LLL/P", "Q77XYZ"};
const std::vector<std::string> cq_words{"", "", "", "", "DX ", "EU ", "NA ", "POTA ", "TEST ", "RU ", "123 "};

std::string from_them(const Station& s, const std::string& us, const std::string& last) {
    return to_them(us, s.call, last);
}

// What a station that keeps to the order says after what it heard from us.
void hears(Station& s, const std::string& text, const std::string& us, Random& r) {
    const Said m = said(text).front();
    const auto say = [&](const std::string& what) {
        s.says = what;
        s.left = between(r, 1, 7);
    };
    if (chance(r, s.slow)) return;  // so they repeat what they said before
    if (m.what == Says::cq && !s.left && chance(r, 0.5))
        return say(from_them(s, us, chance(r, 0.8) ? s.grid : report_text(between(r, -24, 10))));
    if (!same_station(m.to, s.call)) return;
    if (chance(r, s.strays)) return say(to_them(one_of(r, calls), s.call, report_text(-9)));
    if (chance(r, s.wrong)) {
        const std::vector<std::string> wrong{"RR73", "R-03", "+07", "73", "RRR", s.grid, "559 0013", ""};
        return say(from_them(s, us, one_of(r, wrong)));
    }
    const std::string report = report_text(between(r, -24, 10));
    if (m.what == Says::call) say(from_them(s, us, report));
    if (m.what == Says::report) say(from_them(s, us, "R" + report));
    if (m.what == Says::r_report) say(from_them(s, us, chance(r, 0.5) ? "RR73" : "RRR"));
    if (m.what == Says::confirmation) chance(r, 0.6) ? say(from_them(s, us, "73")) : void(s.left = 0);
    if (m.what == Says::goodbye) s.left = 0;
}

// What they do without having heard us.
void idles(Station& s, const std::string& us, Random& r) {
    if (s.left > 0) return;
    s.left = between(r, 1, 8);
    const double what = between(r, 0.0, 1.0);
    if (what < 0.12)
        s.says = "CQ " + one_of(r, cq_words) + s.call + (usual_form(s.call) ? " " + s.grid : "");
    else if (what < 0.18)
        s.says = from_them(s, us, s.grid);
    else if (what < 0.3)
        s.says = to_them(one_of(r, calls), s.call, chance(r, 0.5) ? "RR73" : "-05");
    else
        s.says.clear();
}

std::string hostile(Random& r) {
    const std::vector<std::string> words{"CQ", "<...>", "<>",   "RR73",  "73",    "RRR",
                                         "R-", "+",     "-99",  "Q0ABC", "/",     "Q0ABC/",
                                         "?",  "TU;",   "IO91", "R",     "RR73;", "..."};
    std::string text;
    for (int n = between(r, 0, 6); n > 0; --n) {
        if (chance(r, 0.7)) {
            text += one_of(r, words) + " ";
        } else {
            for (int i = between(r, 1, 12); i > 0; --i) text += static_cast<char>(between(r, 1, 255));
            text += ' ';
        }
    }
    return text;
}

// ---- What happened, for the rules to read

struct Happened {
    enum What { pressed_answer, pressed_cq, auto_on, auto_off, stop, heard, sent, saved } what;
    double time;
    std::string call;  // or, of what was heard and sent, the text
    int sent_db = 0, received_db = 0;
    double turn = 0;
    bool missed = false;  // heard while nobody was in contact with them
};
using Log = std::vector<Happened>;

struct Counts {
    int evenings = 0, sent = 0, saved = 0, cqs = 0, answers = 0, by_auto = 0;
} counts;

void print(const Log& log) {
    const char* names[]{"ANSWER", "CALL CQ", "AUTO ON", "AUTO OFF", "STOP", "heard", "sent", "saved"};
    for (const Happened& h : log)
        std::printf("%.1f %.2f %s %s %d %d\n", h.time, h.turn, names[h.what], h.call.c_str(), h.sent_db,
                    h.received_db);
}

// Nothing is sent without a press or Auto, and one press is one contact.
void check_who_asked(const Log& log) {
    std::string partner;  // whom the last press allows; "*" for the first to answer a CQ
    bool may_cq = false, by_auto = false, nothing = true, contact = false;
    int since = 0;
    for (const Happened& h : log) {
        switch (h.what) {
            case Happened::pressed_answer:
                partner = h.call, may_cq = may_cq && by_auto, nothing = false, since = 0;
                break;
            case Happened::pressed_cq:
                partner = "*", may_cq = true, nothing = contact = false, since = 0;
                break;
            case Happened::auto_on:
                by_auto = true, nothing = false;
                break;
            case Happened::auto_off:
                by_auto = false, since = 0;
                if (contact) may_cq = false;
                break;
            case Happened::stop:
                by_auto = may_cq = false, nothing = true;
                break;
            case Happened::sent: {
                ++since;
                CHECK(!nothing);
                const Said m = said(h.call).front();
                if (m.what == Says::cq) {
                    if (!CHECK(may_cq)) std::fprintf(stderr, "at %.1f\n", h.time);
                    if (by_auto) partner = "*";
                    continue;
                }
                contact = true;
                if (by_auto || partner == "*") {
                    partner = m.to;
                    if (!by_auto) may_cq = false;
                } else {
                    if (!CHECK(same_station(m.to, partner))) std::fprintf(stderr, "at %.1f\n", h.time);
                }
                // Five messages of six tries each, and what they ask for again.
                if (!by_auto) CHECK(since <= 24 + 6 * 6);
                break;
            }
            default:
                break;
        }
    }
}

// The same report for everybody until the contact is saved, and each saved once: when both reports are known
// and they have confirmed, not before and not later.
void check_reports(const Log& log, const std::string& us) {
    struct Contact {
        std::optional<int> given, got;
        bool wants_saving = false;
        double saved = 0;
        bool anew = false;  // we have called them again since
    };
    std::map<std::string, Contact> all;
    for (const Happened& h : log) {
        if (h.what == Happened::sent) {
            const Said m = said(h.call).front();
            if (m.what != Says::call && m.what != Says::report && m.what != Says::r_report) continue;
            Contact& c = all[base_call(m.to)];
            if (h.turn <= c.saved) continue;  // planned before their last message was read
            c.anew = true;
            if (m.what == Says::call) continue;
            if (c.given && !CHECK_EQ(m.db, *c.given)) std::fprintf(stderr, "at %.1f\n", h.time);
            c.given = m.db;
        } else if (h.what == Happened::heard) {
            for (const Said& m : said(h.call)) {
                if (!same_station(m.to, us) || m.from.empty() || same_station(m.from, us)) continue;
                Contact& c = all[base_call(m.from)];
                // The one before this was all that was missing.
                if (!CHECK(!c.wants_saving)) std::fprintf(stderr, "at %.1f\n", h.time);
                // Asked again for the end of the contact before this one.
                if (m.what == Says::r_report && c.saved > 0 && !c.anew) break;
                if (m.what == Says::call && h.missed) c.got.reset();
                if (m.what == Says::report || m.what == Says::r_report) c.got = m.db;
                const bool confirms =
                    m.what == Says::r_report || m.what == Says::confirmation || m.what == Says::goodbye;
                c.wants_saving = confirms && c.given && c.got;
                break;
            }
        } else if (h.what == Happened::saved) {
            Contact& c = all[base_call(h.call)];
            if (!CHECK(c.wants_saving)) std::fprintf(stderr, "at %.1f\n", h.time);
            CHECK_EQ(h.sent_db, c.given.value_or(99));
            CHECK_EQ(h.received_db, c.got.value_or(99));
            c = {};
            c.saved = h.time;
        }
    }
    for (const auto& [call, c] : all) CHECK(!c.wants_saving);
}

// We send while they listen, and never two things in one turn unless a person or their late answer changed
// what we say.
void check_turns(const Log& log, const std::string& us, double turn_s) {
    std::map<std::string, bool> theirs;
    for (const Happened& h : log) {
        if (h.what == Happened::heard) {
            for (const Said& m : said(h.call))
                if (!m.from.empty()) theirs[base_call(m.from)] = ox::digital::Turn{h.turn, turn_s}.even();
        } else if (h.what == Happened::sent) {
            const Said m = said(h.call).front();
            CHECK(same_station(m.from, us));
            if (m.what == Says::cq) continue;
            const auto t = theirs.find(base_call(m.to));
            const bool even = ox::digital::Turn{h.turn, turn_s}.even();
            if (CHECK(t != theirs.end())) CHECK(t->second != even);
        }
    }
}

// ---- An evening

class Evening {
public:
    Evening(unsigned seed, const Rules& rules)
        : r_(seed), p_(rules, 1'800'000'000 + 86400.0 * seed), us_(rules.me.call) {
        const std::vector<std::string> continents{"EU", "NA", "OC", "AS"};
        for (const std::string& call : calls) {
            if (chance(r_, 0.4)) continue;
            stations_.push_back({call, one_of<std::string>(r_, {"JO31", "FN42", "QF22", "KP20"}),
                                 one_of(r_, continents), chance(r_, 0.5), between(r_, -24, 12),
                                 between(r_, 0.3, 1.0), between(r_, 0.4, 1.0), between(r_, 0.0, 0.2),
                                 between(r_, 0.0, 0.2), between(r_, 0.0, 0.3), "", 0});
            Known k = somebody_in(stations_.back().continent, chance(r_, 0.3));
            k.contacted = !k.new_country && chance(r_, 0.2);
            k.contacted_today = k.contacted && chance(r_, 0.5);
            p_.known[call] = k;
        }
    }

    void play(int turns, bool show) {
        for (int i = 0; i < turns; ++i) turn(true);
        // Everybody goes to bed. What was begun comes to its end by itself.
        if (p_.order.is_auto()) set_auto(false);
        for (Station& s : stations_) s.left = 0, s.says.clear();
        for (double end = p_.now + 20 * 60; p_.now < end;) turn(false);
        CHECK(!p_.order.armed());
        CHECK(!p_.given.has_value());
        if (show) print(log_);
        check_who_asked(log_);
        check_reports(log_, us_);
        check_turns(log_, us_, p_.rules.turn_s);
        ++counts.evenings;
        counts.sent += static_cast<int>(p_.air.size());
        counts.saved += static_cast<int>(p_.saved.size());
    }

private:
    struct Coming {
        double time;
        ox::digital::Row row;
        bool operator<(const Coming& o) const { return time < o.time; }
    };

    // Everything up to that moment, with what we sent and saved meanwhile written down in its place.
    void until(double time) {
        p_.until(time);
        note();
    }
    void note() {
        for (; seen_ < p_.air.size(); ++seen_)
            log_.push_back(
                {Happened::sent, p_.air[seen_].time, p_.air[seen_].text, 0, 0, p_.air[seen_].turn});
        for (; kept_ < p_.saved.size(); ++kept_) {
            const Saved& s = p_.saved[kept_];
            log_.push_back({Happened::saved, p_.now, s.call, s.sent_db, s.received_db});
            CHECK(s.began > 0 && s.began <= s.ended);
        }
    }

    void turn(bool anybody) {
        const double s = p_.rules.turn_s, begins = p_.turn(), ends = begins + s;
        const bool even = ox::digital::Turn{begins, s}.even();
        const Sent* ours = p_.air.empty() ? nullptr : &p_.air.back();
        for (Station& st : stations_) {
            if (st.even != even) continue;
            // What we sent in the turn before this one, if it was whole.
            if (ours && ours->whole && ours->turn == begins - s && chance(r_, st.hears_us))
                hears(st, ours->text, us_, r_);
            if (anybody) idles(st, us_, r_);
            if (st.left-- > 0 && !st.says.empty() && chance(r_, st.read)) say(st, ends);
        }
        if (anybody && chance(r_, 0.3)) comes(hostile(r_), begins, ends, -5);
        while (!coming_.empty() && coming_.begin()->time < ends) {
            const Coming next = *coming_.begin();
            coming_.erase(coming_.begin());
            press(anybody, std::max(p_.now, next.time));
            read(next);
        }
        press(anybody, ends - 0.01);
        until(ends);
    }

    void say(const Station& st, double ends) {
        const double begins = ends - p_.rules.turn_s;
        comes(st.says, begins, ends, st.db + between(r_, -3, 3));
        if (chance(r_, 0.1)) comes(st.says, begins, ends, st.db + between(r_, -9, 0));  // read twice
    }
    void comes(const std::string& text, double begins, double ends, int db) {
        const double scale = p_.rules.turn_s / 15;
        const double when = ends + scale * (chance(r_, 0.7) ? between(r_, -2.0, 0.0) : between(r_, 0.0, 4.0));
        ox::digital::Row row;
        row.time = begins;
        row.text = text;
        row.snr_db = static_cast<float>(db);
        coming_.insert({when, row});
    }

    void read(const Coming& c) {
        until(c.time);
        for (const Sent& s : p_.air)
            if (s.turn == c.row.time) return;  // nobody hears while sending
        const Rows::Entry& e = rows_.add(c.row, us_);
        const Contact* now = p_.order.contact();
        const bool with_them = now && same_station(now->call, e.said.from);
        log_.push_back({Happened::heard, p_.now, c.row.text, 0, 0, c.row.time, !with_them});
        p_.order.heard(e.message, p_.now);
        p_.act();
        note();
    }

    void set_auto(bool on) {
        log_.push_back({on ? Happened::auto_on : Happened::auto_off, p_.now, ""});
        p_.set_auto(on);
        note();
    }

    void press(bool anybody, double before) {
        if (!anybody || !chance(r_, 0.04)) return;
        until(between(r_, p_.now, before));
        const double what = between(r_, 0.0, 1.0);
        if (what < 0.5) {
            // One of the last twenty rows, whatever is in it.
            const auto* e = rows_.find(std::max<int64_t>(1, rows_.last() - between(r_, 0, 20)));
            if (!e || e->said.from.empty() || same_station(e->said.from, us_)) return;
            const Rows::Choice c = rows_.choice(*e, us_);
            const bool same = p_.order.contact() && same_station(p_.order.contact()->call, c.call);
            log_.push_back({Happened::pressed_answer, p_.now, c.call});
            const bool refused = p_.order.answer(c.message, c.call, p_.now).has_value();
            if (refused) log_.pop_back();
            if (!refused && !same) ++counts.answers;
            p_.act();
        } else if (what < 0.75) {
            log_.push_back({Happened::pressed_cq, p_.now, ""});
            p_.call_cq();
            ++counts.cqs;
        } else if (what < 0.9) {
            set_auto(!p_.order.is_auto());
            ++counts.by_auto;
        } else {
            log_.push_back({Happened::stop, p_.now, ""});
            p_.stop();
        }
        note();
    }

    Random r_;
    Played p_;
    std::string us_;
    std::vector<Station> stations_;
    std::multiset<Coming> coming_;
    Rows rows_;
    Log log_;
    size_t seen_ = 0, kept_ = 0;
};

// Any text at all: it must not end the program, and nothing it says makes the radio send.
void test_hostile() {
    Random r(62);
    Played p;
    Rows rows;
    for (int i = 0; i < 100'000; ++i) {
        const std::string text = hostile(r);
        ox::digital::Row row;
        row.time = p.turn() - 15;
        row.text = text;
        const auto& e = rows.add(row, "Q0ABC");
        p.order.heard(e.message, p.now);
        if (i % 100 == 0) p.turns(1);
    }
    CHECK(p.air.empty());
    CHECK(p.saved.empty());
    for (const char* text : {"", " ", "CQ", "A B +", "CQ CQ CQ CQ", "Q0ABC", "Q0ABC <...> -07", "/ / /"})
        CHECK(said(text).front().from.empty());
}
}  // namespace

int main(int argc, char** argv) {
    // One number plays that evening alone, and prints it.
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    for (int i = 0; i < 400; ++i) {
        if (only >= 0 && i != only) continue;
        Rules rules = Played::usual();
        if (i % 4 == 1) rules.turn_s = 7.5, rules.late_s = 1.0;
        if (i % 4 == 2) rules.turn_s = 3.75, rules.late_s = 0.5;
        if (i % 8 == 3) rules.me.call = "PA/Q0ABC";
        const int before = check_failures;
        Evening(static_cast<unsigned>(i), rules).play(480, only >= 0);
        if (check_failures != before) {
            std::fprintf(stderr, "evening %d\n", i);
            if (check_failures > 20) break;
        }
    }
    if (only < 0) test_hostile();
    std::printf(
        "%d evenings: %d messages sent, %d contacts saved; pressed: %d answers, %d calls for CQ, %d "
        "times Auto\n",
        counts.evenings, counts.sent, counts.saved, counts.answers, counts.cqs, counts.by_auto);
    if (only < 0) CHECK(counts.saved > 1000);  // or else the evenings prove nothing
    return checks_failed();
}
