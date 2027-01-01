#include "uploads.hpp"

#include <algorithm>
#include <ctime>

#include "common/text.hpp"
#include "log_words.hpp"

namespace ox {
namespace {
// The contact's fields that say how it stands there. Club Log only says when its match was made.
struct Site {
    std::string id, name, sent, sent_date, confirmed, confirmed_date;
};
const std::vector<Site> all_sites{
    {"lotw", "LoTW", "lotw_qsl_sent", "lotw_qslsdate", "lotw_qsl_rcvd", "lotw_qslrdate"},
    {"qrz", "QRZ", "qrzcom_qso_upload_status", "qrzcom_qso_upload_date", "qrzcom_qso_download_status",
     "qrzcom_qso_download_date"},
    {"eqsl", "eQSL", "eqsl_qsl_sent", "eqsl_qslsdate", "eqsl_qsl_rcvd", "eqsl_qslrdate"},
    {"clublog", "Club Log", "clublog_qso_upload_status", "clublog_qso_upload_date", "",
     "app_ox62_clublog_match_date"},
};

const Site& site_called(const std::string& id) {
    for (const Site& site : all_sites)
        if (site.id == id) return site;
    throw Refused("There's no such site.");
}

bool is_confirmed(const Site& site, const json& c) {
    return site.confirmed.empty() ? c.at(site.confirmed_date) != "" : c.at(site.confirmed) == "Y";
}
bool was_sent(const Site& site, const json& c) {
    return c.at(site.sent) == "Y" || c.at(site.sent) == "M";
}
// The same two in SQL.
std::string confirmed_sql(const Site& site) {
    return site.confirmed.empty() ? site.confirmed_date + "<>''" : site.confirmed + "='Y'";
}
std::string gone_sql(const Site& site) {
    return "(" + site.sent + " IN('Y','M') OR " + confirmed_sql(site) + ")";
}
const std::string can_go_sql = "band<>'' AND mode<>''";

// Never the note or the comment, nor whatever else a log said.
const std::string site_fields =
    "id, contacts.at AS at, station_callsign, call, qso_date, time_on, qso_date_off, time_off, band, freq, "
    "mode, submode, "
    "rst_sent, rst_rcvd, tx_pwr, name, qth, gridsquare, my_gridsquare, sota_ref, pota_ref, wwff_ref, iota, "
    "sig, "
    "sig_info, my_sota_ref, my_pota_ref, my_wwff_ref, my_iota, my_sig, my_sig_info, fields";
// What else a site has to know about a contact over a satellite, or on two bands. The rest of what its own
// log said stays here.
const std::vector<std::string> more_site_fields = {"prop_mode", "sat_name", "band_rx", "freq_rx"};

json for_a_site(json row) {
    const json more =
        row["fields"].is_string() ? json::parse(row["fields"].get<std::string>(), nullptr, false) : json();
    row.erase("fields");
    for (const auto& name : more_site_fields)
        if (more.is_object() && more.contains(capitals(name))) row[name] = more[capitals(name)];
    return row;
}
}  // namespace

const std::vector<std::string>& Uploads::sites() {
    static const std::vector<std::string> ids = [] {
        std::vector<std::string> all;
        for (const Site& site : all_sites) all.push_back(site.id);
        return all;
    }();
    return ids;
}

bool Uploads::can_go(const json& c) {
    return c.at("band") != "" && c.at("mode") != "";
}

std::string Uploads::fields() {
    std::string all;
    for (const Site& site : all_sites)
        for (const auto& name : {site.sent, site.confirmed, site.confirmed_date})
            if (!name.empty()) all += (all.empty() ? "" : ", ") + name;
    return all;
}

void Uploads::wait(int64_t contact, const std::vector<std::string>& sites) {
    for (const auto& site : sites)
        db_.run("INSERT INTO uploads(site, contact, state, at, reason) VALUES(?,?,'waiting',?,'')",
                {site, contact, std::time(nullptr)});
}

void Uploads::take_out(int64_t contact) {
    db_.run("DELETE FROM uploads WHERE contact=?", {contact});
}

json Uploads::of(const json& c) {
    const json queue = db_.rows("SELECT site, state, at, reason FROM uploads WHERE contact=?", {c.at("id")});
    json all = json::array();
    for (const Site& site : all_sites) {
        const auto row =
            std::find_if(queue.begin(), queue.end(), [&](const json& one) { return one["site"] == site.id; });
        if (is_confirmed(site, c))
            all.push_back({{"site", site.id}, {"state", "confirmed"}, {"at", nullptr}, {"reason", ""}});
        else if (row != queue.end())
            all.push_back(*row);
        else if (was_sent(site, c))
            all.push_back({{"site", site.id}, {"state", "sent"}, {"at", nullptr}, {"reason", ""}});
    }
    return all;
}

std::string Uploads::gone_to(const json& c) {
    std::vector<std::string> names;
    for (const auto& one : of(c))
        if (one["state"] != "waiting" && one["state"] != "refused")
            names.push_back(site_called(one["site"]).name);
    std::string words;
    for (size_t i = 0; i < names.size(); ++i)
        words += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return words;
}

json Uploads::waiting(const json& which) {
    const std::string site = site_called(which.at("site")).id;
    const int64_t now = std::time(nullptr);
    // One saved before the clock was set has its hour from here on.
    if (clock_is_set())
        db_.run("UPDATE contacts SET send_after=? WHERE send_after>0 AND send_after<?",
                {now + 3600, clock_start});
    const bool lost = which.value("state", "") == "unknown", at_once = lost || which.value("now", false);
    const std::string states = lost      ? "state IN('unknown','sending')"
                               : at_once ? "state IN('waiting','refused')"
                                         : "state='waiting'";
    json rows =
        db_.rows("SELECT " + site_fields +
                     ", state, uploads.at AS told, reason FROM uploads JOIN contacts ON id=contact WHERE "
                     "site=? AND " +
                     states + " AND contact>? AND send_after<=? ORDER BY contact LIMIT ?",
                 {site, which.value("after", int64_t{0}), at_once ? INT64_MAX : now,
                  std::clamp<int64_t>(which.value("limit", int64_t{100}), 0, 1000)});
    for (json& row : rows) row = for_a_site(std::move(row));
    return rows;
}

json Uploads::done(const json& report) {
    Transaction both(db_);
    const json answer = tell(report);
    both.commit();
    return answer;
}

json Uploads::done_all(const std::string& site, const json& reports) {
    json sending = json::array();
    Transaction all(db_);
    for (json report : reports) {
        report["site"] = site;
        try {
            if (json contact = tell(report); !contact.is_null()) sending.push_back(std::move(contact));
        } catch (const Refused&) {  // deleted meanwhile, or not waiting any more
        }
    }
    all.commit();
    return sending;
}

void Uploads::mark_confirmed(const std::string& site, int64_t contact, const std::string& date) {
    tell({{"site", site}, {"id", contact}, {"state", "confirmed"}, {"date", date}});
}

json Uploads::tell(const json& report) {
    const Site site = site_called(report.at("site"));
    const std::string state = report.at("state"), reason = report.value("reason", "");
    const int64_t id = report.at("id"), now = std::time(nullptr);
    const json contact = db_.row("SELECT " + site_fields + " FROM contacts WHERE id=?", {id});
    if (contact.is_null()) throw Refused("That entry isn't there any more.");
    if (state == "sending") {
        if (!db_.run("UPDATE uploads SET state='sending', at=?, reason='' WHERE site=? AND contact=? AND "
                     "state IN('waiting','refused')",
                     {now, site.id, id}))
            throw Refused("That contact isn't waiting for this site.");
        return for_a_site(contact);
    }
    if (state == "sent" || state == "confirmed") {
        const bool sent = state == "sent";
        const std::string mark = sent ? site.sent : site.confirmed, said = report.value("date", ""),
                          date = time_of(said, "") ? said : written(now).date;
        db_.run("UPDATE contacts SET " + (mark.empty() ? "" : mark + "='Y', ") +
                    (sent ? site.sent_date : site.confirmed_date) + "=? WHERE id=?",
                {date, id});
        db_.run("DELETE FROM uploads WHERE site=? AND contact=?", {site.id, id});
        return {};
    }
    if (state != "waiting" && state != "refused" && state != "unknown")
        throw Refused("There's no such state.");
    db_.run("UPDATE uploads SET state=?, at=?, reason=? WHERE site=? AND contact=?",
            {state, now, reason, site.id, id});
    return {};
}

int64_t Uploads::send_older(const std::string& id) {
    const Site site = site_called(id);
    return db_.run(
        "INSERT OR IGNORE INTO uploads(site, contact, state, at, reason) SELECT ?, id, 'waiting', ?, ''"
        " FROM contacts WHERE " +
            can_go_sql + " AND NOT " + gone_sql(site),
        {site.id, std::time(nullptr)});
}

json Uploads::counts() {
    json all = json::array();
    for (const Site& site : all_sites) {
        const std::string gone = gone_sql(site);
        json row = db_.row("SELECT count(CASE WHEN " + gone +
                               " OR state IN('sending','unknown') THEN 1 END) AS sent,"
                               " count(CASE WHEN state='waiting' THEN 1 END) AS waiting,"
                               " count(CASE WHEN " +
                               confirmed_sql(site) +
                               " THEN 1 END) AS confirmed,"
                               " count(CASE WHEN state IS NULL AND " +
                               can_go_sql + " AND NOT " + gone +
                               " THEN 1 END) AS older"
                               " FROM contacts LEFT JOIN uploads ON contact=id AND site=?",
                           {site.id});
        row["site"] = site.id;
        all.push_back(row);
    }
    return all;
}

void Uploads::import_from(Db& theirs, int64_t their_contact, int64_t contact) {
    for (const auto& row :
         theirs.rows("SELECT site, state, at, reason FROM uploads WHERE contact=?", {their_contact})) {
        const std::string state = row["state"] == "sending" ? "unknown" : row["state"];
        if (state != "waiting" && state != "refused" && state != "unknown")
            throw Refused("There's no such state.");
        db_.run("INSERT INTO uploads(site, contact, state, at, reason) VALUES(?,?,?,?,?)",
                {site_called(row["site"]).id, contact, state, row["at"].get<int64_t>(),
                 plain_text(row["reason"], "The reason", 200)});
    }
}
}  // namespace ox
