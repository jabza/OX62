#pragma once
// Which contact still has to go to which online logbook, and what that one said. What has gone, and what was
// confirmed, is in the contact's own fields, so it goes along with the log. The network is Online's.
#include <string>
#include <vector>

#include "db.hpp"

namespace ox {
class Uploads {
public:
    explicit Uploads(Db& db) : db_(db) {}

    // The four, by the names they have in the settings: lotw, qrz, eqsl and clublog.
    static const std::vector<std::string>& sites();
    static bool can_go(const json& contact);  // nobody takes one from the CB band, or without a mode

    void wait(int64_t contact, const std::vector<std::string>& sites);
    void take_out(int64_t contact);

    // Where the contact stands: [{site, state, at, reason}, …]. `at` is null for what only its fields say.
    json of(const json& contact);
    // "LoTW and QRZ", the sites it has gone to or is on its way to, or nothing.
    std::string gone_to(const json& contact);

    // What Online may send to {site} now, at most {limit}, after contact {after}: only the fields that a site
    // gets, and with them `state`, `told` (when that was) and `reason`. {now} is for Sync now, which doesn't
    // wait for the hour and tries refused ones again. {state: "unknown"} is for those that were sent and
    // never answered, or are on their way at this moment.
    json waiting(const json& which);
    // {id, site, state, reason, date}. "sending" comes before the request goes out, and is answered with the
    // contact as it is by then: from there on nobody can correct it.
    json done(const json& report);
    // The same for many at once: [{id, state, reason, date}, …]. The answer is the contacts that are on their
    // way now, without those that can't be sent any more.
    json done_all(const std::string& site, const json& reports);
    void mark_confirmed(const std::string& site, int64_t contact, const std::string& date);
    int64_t send_older(const std::string& site);
    // [{site, sent, waiting, confirmed, older}, …]
    json counts();

    // Those fields of a contact, for an SQL question whose rows go to of().
    static std::string fields();
    void import_from(Db& theirs, int64_t their_contact, int64_t contact);

    // Whether a request that was cut off by a restart has arrived, nobody knows.
    void after_start() { db_.run("UPDATE uploads SET state='unknown' WHERE state='sending'"); }

private:
    json tell(const json& report);
    Db& db_;
};
}  // namespace ox
