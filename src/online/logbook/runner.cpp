#include "runner.hpp"

#include <algorithm>
#include <cmath>

#include "../hostile.hpp"
#include "common/log.hpp"

namespace ox::online::logbook {
namespace {
constexpr double minute = 60, hour = 3600, day = 86400;
constexpr double first_wait_s = 5 * minute, longest_wait_s = hour;
constexpr double answer_due_s = 5 * minute;  // a site that was slow may still be writing it down
constexpr size_t confirmed_at_once = 500;    // what the Logbook takes
constexpr int lost_at_once = 50;
}  // namespace

Runner::Runner(Online& online, std::unique_ptr<Site> site, std::function<void()> changed)
    : online_(online),
      site_(std::move(site)),
      changed_(std::move(changed)),
      logbook_(online.bus(), "Logbook") {
    const auto kept = online_.card().read(std::string("site_") + id());
    if (!kept) return;
    const json& k = kept->value;
    no_sending_ = text_of(k, "no_sending", 300);
    no_fetching_ = text_of(k, "no_fetching", 300);
    since_ = text_of(k, "since", 40);
    fetched_ = number_of(k, "fetched").value_or(0);
    synced_ = number_of(k, "synced").value_or(0);
}

void Runner::keep() const {
    online_.card().write(std::string("site_") + id(), {online_.clock().now(),
                                                       {{"no_sending", no_sending_},
                                                        {"no_fetching", no_fetching_},
                                                        {"since", since_},
                                                        {"fetched", fetched_},
                                                        {"synced", synced_}}});
}

bool Runner::says(const char* setting, bool otherwise) const {
    return online_.settings().get(std::string("logbook.") + id() + "." + setting, otherwise);
}
bool Runner::may_send() const {
    return is_on() && site_->missing_to_send().empty() && no_sending_.empty();
}
bool Runner::may_fetch() const {
    return is_on() && says("confirmations", true) && site_->missing_to_fetch().empty() &&
           no_fetching_.empty();
}
bool Runner::can_ask() const {
    return online_.fetcher().has_network() &&
           online_.fetcher().free_at(id()) < online_.clock().now() + minute / 2;
}

void Runner::login_known() {
    site_->login_changed();
}

// Another login: what was wrong with the old one says nothing about it. Nor do its confirmations.
void Runner::login_changed() {
    site_->login_changed();
    no_sending_.clear();
    no_fetching_.clear();
    trouble_.clear();
    failed_ = 0;
    again_ = 0;
    since_.clear();
    fetched_ = 0;
    tested_ = nullptr;
    keep();
}

void Runner::look() {
    const bool by_itself = online_.settings().get("logbook.auto_sync", true);
    if (busy_ || !by_itself || again_ > online_.clock().now() || !can_ask()) return;
    if (may_send() || may_fetch()) begin(false);
}

void Runner::sync() {
    if (!is_on()) return;
    sync_next_ = true;
    if (!busy_) begin(true);
}

void Runner::begin(bool by_hand) {
    busy_ = true;
    by_hand_ = by_hand;
    after_ = 0;
    tried_.clear();
    if (by_hand) {
        sync_next_ = false;
        no_sending_.clear();
        no_fetching_.clear();
        again_ = 0;
        changed_();
    }
    deliver([this] { next_contacts(); });
}

void Runner::end() {
    busy_ = by_hand_ = false;
    if (sync_next_) return begin(true);
    changed_();
}

// ---- Sending

void Runner::next_contacts() {
    if (!may_send() || !can_ask()) return look_for_lost();
    const json which{{"site", id()},
                     {"limit", std::max<size_t>(site_->at_once(), 20)},
                     {"after", after_},
                     {"now", by_hand_}};
    logbook_.look("uploads", which, [this](const Answer& a) {
        if (!a.ok || !a.value.is_array()) return end();
        choose(a.value);
    });
}

void Runner::choose(const json& rows) {
    if (rows.empty()) return look_for_lost();
    json chosen = json::array();
    std::string group;
    bool left = false;
    int64_t last = after_;
    for (const json& row : rows) {
        const Contact c = contact_from(row);
        last = std::max(last, c.id);
        if (tried_.contains(c.id)) continue;
        if (const std::string why = site_->not_ours(c); !why.empty()) {
            tried_.insert(c.id);
            if (why != c.reason) report(c.id, "waiting", why);  // said once
            continue;
        }
        if (chosen.empty()) group = site_->group(c);
        if (chosen.size() == site_->at_once() || site_->group(c) != group) {
            left = true;
            continue;
        }
        chosen.push_back({{"id", c.id}, {"state", "sending"}});
    }
    if (!left) after_ = last;
    if (chosen.empty()) return deliver([this] { next_contacts(); });
    // From here on nobody can correct them. What goes is how they are now.
    deliver([this, chosen] {
        logbook_.change("upload_done", {{"site", id()}, {"contacts", chosen}},
                        [this, chosen](const Answer& a) {
                            if (!a.ok || !a.value.is_array()) return end();
                            for (const json& c : chosen) tried_.insert(c.at("id").get<int64_t>());
                            send(a.value);
                        });
    });
}

// Somebody may have corrected one a moment ago, so it's looked at once more.
void Runner::send(const json& rows) {
    std::vector<Contact> contacts;
    for (const json& row : rows) {
        Contact c = contact_from(row);
        const std::string why = site_->not_ours(c);
        const bool fits = contacts.empty() || site_->group(c) == site_->group(contacts[0]);
        if (why.empty() && fits)
            contacts.push_back(std::move(c));
        else
            report(c.id, "waiting", why);
    }
    if (contacts.empty()) return deliver([this] { next_contacts(); });
    site_->send(contacts, [this, contacts](const Sent& s) { sent(contacts, s); });
}

void Runner::sent(const std::vector<Contact>& contacts, const Sent& s) {
    const bool complete = s.went == Went::done && s.results.size() == contacts.size();
    for (size_t i = 0; i < contacts.size(); ++i) {
        const int64_t contact = contacts[i].id;
        if (!complete) {
            const bool lost = s.went == Went::not_known || s.went == Went::done;
            report(contact, lost ? "unknown" : "waiting",
                   lost ? std::string(name()) + " never answered. Look there whether it has this one." : "");
            continue;
        }
        const Result& r = s.results[i];
        report(contact,
               r.state == Result::sent      ? "sent"
               : r.state == Result::refused ? "refused"
                                            : "waiting",
               r.why);
        if (r.state == Result::again) {
            tried_.erase(contact);
            after_ = 0;
        }
        if (r.state == Result::sent) synced_ = online_.clock().now();
    }
    if (complete) {
        failed_ = 0;
        trouble_.clear();
        return deliver([this] { next_contacts(); });
    }
    if (s.went == Went::refused)
        stop(s.message, true);
    else
        later(s.message);
    deliver([this] { look_for_lost(); });
}

// The login is wrong. Once is enough to know that, and the sites lock out who goes on trying.
void Runner::stop(const std::string& message, bool sending) {
    if (sending || site_->one_login()) no_sending_ = message;
    if (!sending || site_->one_login()) no_fetching_ = message;
    log_warning(std::string(name()) + ": " + message);
    keep();
}

void Runner::later(const std::string& message) {
    if (!online_.fetcher().has_network()) return;  // that isn't the site's fault
    trouble_ = message;
    again_ =
        online_.clock().now() + std::min(longest_wait_s, first_wait_s * std::pow(2, std::min(failed_++, 10)));
}

// ---- What was sent and never answered

void Runner::look_for_lost() {
    const double now = online_.clock().now();
    if (!is_on() || !can_ask() || (!by_hand_ && lost_looked_ + hour > now) || again_ > now) return fetch();
    lost_looked_ = now;
    logbook_.look(
        "uploads", {{"site", id()}, {"state", "unknown"}, {"limit", lost_at_once}}, [this](const Answer& a) {
            if (!a.ok || !a.value.is_array()) return end();
            std::vector<Contact> lost;
            for (const json& row : a.value) {
                lost.push_back(contact_from(row));
                // It was on its way when this program stopped. Nothing is on its way now.
                if (row.value("state", "") == "sending")
                    report(lost.back().id, "unknown",
                           std::string(name()) + " never answered. Look there whether it has this one.");
            }
            deliver([this, lost = std::move(lost)] { look_for(lost); });
        });
}

void Runner::look_for(std::vector<Contact> lost) {
    const double now = online_.clock().now();
    std::erase_if(lost, [&](const Contact& c) {
        const auto before = looked_for_.find(c.id);
        const bool lately = before != looked_for_.end() && !by_hand_ && before->second + day > now;
        return lately || static_cast<double>(c.told) + answer_due_s > now || !site_->not_ours(c).empty();
    });
    if (lost.empty() || !can_ask() || !site_->missing_to_send().empty() || !no_fetching_.empty())
        return fetch();
    const Contact c = lost.back();
    lost.pop_back();
    site_->look_for(c, [this, c, lost = std::move(lost)](There there) {
        if (there == There::no_answer) {
            later(std::string(name()) + " doesn't answer as it should.");
            return fetch();
        }
        if (there == There::no_login) stop(std::string(name()) + " refused the login.", false);
        if (there == There::yes) report(c.id, "sent");
        if (there == There::no) report(c.id, "waiting");  // it goes with the next round
        looked_for_[c.id] = online_.clock().now();
        deliver([this, lost] { look_for(lost); });
    });
}

// ---- Confirmations

void Runner::fetch() {
    const double now = online_.clock().now();
    const bool due = by_hand_ || fetched_ + day <= now || fetched_ > now;
    if (!may_fetch() || !can_ask() || !due || again_ > now) return end();
    site_->fetch(since_, [this](const Fetched& f) {
        if (f.went == Went::done) return tell_confirmed(f);
        if (f.went == Went::refused)
            stop(f.message, false);
        else
            later(f.message);
        end();
    });
}

// In pieces, as the first time there can be many thousands.
void Runner::tell_confirmed(const Fetched& f) {
    json some = json::array();
    while (some.size() < confirmed_at_once) {
        const std::optional<Confirmed> c = f.next();
        if (!c) break;
        some.push_back(to_json(*c));
    }
    if (!some.empty())
        return logbook_.change("confirmed", {{"site", id()}, {"contacts", some}}, [this, f](const Answer& a) {
            if (!a.ok) return end();  // all of it comes again the next time
            tell_confirmed(f);
        });
    since_ = f.since;
    fetched_ = synced_ = online_.clock().now();
    failed_ = 0;
    trouble_.clear();
    keep();
    end();
}

// ---- Telling the Logbook

void Runner::report(int64_t contact, const std::string& state, const std::string& why) {
    outbox_.push_back({{"id", contact}, {"state", state}, {"reason", why}});
}

void Runner::deliver(std::function<void()> then) {
    if (outbox_.empty()) {
        // Not from here, or a long list would be as many calls inside each other.
        online_.loop().post([then = std::move(then), alive = std::weak_ptr(alive_)] {
            if (!alive.expired()) then();
        });
        return;
    }
    logbook_.change("upload_done", {{"site", id()}, {"contacts", outbox_}},
                    [this, n = outbox_.size(), then = std::move(then)](const Answer& a) {
                        // Without the Logbook it waits here. Nothing else is done before it's told.
                        if (!a.ok) return end();
                        outbox_.erase(outbox_.begin(), outbox_.begin() + static_cast<long>(n));
                        keep();
                        then();
                    });
}

// ---- For the person

void Runner::test() {
    if (const std::string missing = site_->missing_to_send(); !missing.empty()) throw Refused(missing);
    if (!online_.fetcher().has_network()) throw Refused("There's no internet.");
    if (std::exchange(testing_, true)) return;
    site_->test([this](const Tested& t) {
        testing_ = false;
        const std::string works = t.message.empty() ? "It works." : "It works. " + t.message;
        tested_ = {
            {"time", online_.clock().now()}, {"works", t.works}, {"message", t.works ? works : t.message}};
        if (t.works) {
            no_sending_.clear();
            no_fetching_.clear();
            trouble_.clear();
            failed_ = 0;
            again_ = 0;
            keep();
        }
        changed_();
        look();
    });
    changed_();
}

json Runner::state() const {
    std::string state = "working", message;
    const std::string missing = site_->missing_to_send();
    if (!is_on()) {
        state = "off";
    } else if (!missing.empty()) {
        state = "missing";
        message = missing;
    } else if (!no_sending_.empty() || !no_fetching_.empty()) {
        state = "refused";
        message = no_sending_.empty() ? no_fetching_ : no_sending_;
    } else if (!trouble_.empty()) {
        state = "no_answer";
        message = trouble_ + " OX62 tries again by itself.";
    } else if (says("confirmations", true)) {
        message = site_->missing_to_fetch();
    }
    return {{"site", id()},        {"state", state},
            {"message", message},  {"fetched", static_cast<int64_t>(fetched_)},
            {"testing", testing_}, {"tested", tested_}};
}
}  // namespace ox::online::logbook
