#pragma once
// Keeps one site up to date: sends what waits in the Logbook, sees to what was never answered, and fetches
// the confirmations. The same for all four sites.
//
// What matters most is that no contact goes twice. So the Logbook writes down that a contact is on its way
// before the site is asked, and what came of it after. When this program or the radio stops in between, or no
// answer comes, nobody knows whether it has arrived: then it's "unknown", the site is asked where that is
// possible, and it only goes again when the site certainly hasn't got it.
#include <map>
#include <memory>
#include <set>
#include <string>

#include "site.hpp"

namespace ox::online::logbook {
class Runner {
public:
    Runner(Online& online, std::unique_ptr<Site> site, std::function<void()> changed);

    const char* id() const { return site_->id(); }
    const char* name() const { return site_->name(); }
    bool is_on() const { return says("on", false); }

    void login_known();  // for the first time since the start
    void login_changed();
    void look();  // whether there is something to do: each minute, and when something has changed
    void sync();  // by a person's press: all that waits now, refused ones too, and the confirmations
    void test();  // Refused when it can't be tried
    bool syncing() const { return by_hand_ || sync_next_; }

    json state() const;
    double synced() const { return synced_; }  // when something was last sent or fetched

private:
    // One round, in this order. Each step calls the next one.
    void begin(bool by_hand);
    void next_contacts();
    void choose(const json& rows);
    void send(const json& contacts);
    void sent(const std::vector<Contact>& contacts, const Sent& s);
    void look_for_lost();
    void look_for(std::vector<Contact> lost);
    void fetch();
    void tell_confirmed(const Fetched& f);
    void end();

    // Tells the Logbook, which may be away for a moment. then is called when it has all of it.
    void report(int64_t id, const std::string& state, const std::string& why = "");
    void deliver(std::function<void()> then);

    bool says(const char* setting, bool otherwise) const;
    bool may_send() const;
    bool may_fetch() const;
    bool can_ask() const;  // there is a network, and the site isn't being left alone
    void stop(const std::string& message, bool sending);
    void later(const std::string& message);
    void keep() const;

    Online& online_;
    std::unique_ptr<Site> site_;
    std::function<void()> changed_;
    Client logbook_;

    bool busy_ = false, by_hand_ = false, sync_next_ = false, testing_ = false;
    int64_t after_ = 0;        // the contacts up to this one have had their turn in this round
    std::set<int64_t> tried_;  // and these
    json outbox_ = json::array();
    std::map<int64_t, double> looked_for_;  // when the site was last asked about a lost one
    double lost_looked_ = 0;

    // Why nothing is sent or fetched until the login is another one, or a person presses.
    std::string no_sending_, no_fetching_;
    std::string trouble_;  // the site doesn't answer
    int failed_ = 0;
    double again_ = 0;  // when it's tried again
    double fetched_ = 0, synced_ = 0;
    std::string since_;
    json tested_;
    std::shared_ptr<void> alive_ = std::make_shared<char>();
};
}  // namespace ox::online::logbook
