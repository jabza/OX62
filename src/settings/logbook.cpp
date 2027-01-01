#include "logbook.hpp"

#include <systemd/sd-daemon.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <set>

#include "adif.hpp"
#include "common/log.hpp"
#include "contact.hpp"
#include "log_rows.hpp"
#include "log_words.hpp"
#include "store.hpp"

namespace ox {
namespace {
constexpr size_t biggest_import = 4 * 1024 * 1024;  // the radio needs seconds for this already
constexpr size_t smallest_part = 64 * 1024;         // no contact is longer
constexpr int exported_at_once = 1000;
constexpr size_t biggest_export = 2 * 1024 * 1024;  // D-Bus takes no message over 32 MB
constexpr int64_t hour = 3600;

const std::string gone_meanwhile = "That entry isn't there any more.";

// The table has a column for each of ADIF's fields that we use.
const std::string fields = joined(contact_fields(), ", ") + ", ";

// Stations' name for a country is the same for every contact there. What the contact's own log called it
// counts when Stations doesn't know, and is what goes out again.
const std::string country = "ifnull(nullif(entity,''),country)";
const std::string shown_fields =
    "id, at, " + fields + "filled, send_after, " + country + " AS shown_country, ifnull(flag,'') AS flag";
const std::string my_place =
    "coalesce(nullif(my_sota_ref,''),nullif(my_pota_ref,''),nullif(my_wwff_ref,''),nullif(my_iota,''),"
    "my_sig_info)";
constexpr const char* my_place_fields[] = {"my_sota_ref", "my_pota_ref", "my_wwff_ref",
                                           "my_iota",     "my_sig",      "my_sig_info"};

const std::string confirmed =
    "(lotw_qsl_rcvd='Y' OR eqsl_qsl_rcvd='Y' OR qrzcom_qso_download_status='Y' OR"
    " app_ox62_clublog_match_date<>'' OR qsl_rcvd='Y')";

// LSB and USB are the same mode to a logbook, and many logs don't say which part of a mode it was.
const std::string same_mode = "(mode=? AND (mode='SSB' OR submode='' OR ?='' OR submode=?))";
void add_mode(json& values, const AdifMode& m) {
    values.insert(values.end(), {m.mode, m.submode, m.submode});
}

Where contacts_where(const json& which) {
    Where w = where(which, "at", country,
                    {"call", "name", "qth", country, "gridsquare", "comment", "notes", "sota_ref", "pota_ref",
                     "wwff_ref", "iota", "sig_info", my_place});
    if (const std::string mode = which.value("mode", ""); !mode.empty()) {
        const AdifMode m = adif_mode(mode);
        w.sql += " AND (submode=? OR (mode=? AND ?=''))";
        w.values.insert(w.values.end(), {m.submode.empty() ? m.mode : m.submode, m.mode, m.submode});
    }
    if (const std::string place = which.value("my_reference", ""); !place.empty())
        w.add(my_place + "=?", place);
    return w;
}

// What is kept as JSON in a column.
json parsed(const json& text, json otherwise) {
    json all = text.is_string() ? json::parse(text.get<std::string>(), nullptr, false) : json();
    return all.type() == otherwise.type() ? all : otherwise;
}

// In the order of contact_fields(), then fields, filled and at.
json values_of(const json& c) {
    json values = json::array();
    for (const auto& field : contact_fields()) values.push_back(c.at(field));
    for (const char* name : {"fields", "filled"})
        values.push_back(c.at(name).empty() ? json() : json(c[name].dump()));
    values.push_back(c.at("at"));
    return values;
}
}  // namespace

const Layout logbook_layout{
    {
        "CREATE TABLE contacts(id INTEGER PRIMARY KEY AUTOINCREMENT, at INTEGER NOT NULL,"
        " call TEXT NOT NULL, qso_date TEXT NOT NULL, time_on TEXT NOT NULL, qso_date_off TEXT NOT NULL,"
        " time_off TEXT NOT NULL, band TEXT NOT NULL, freq TEXT NOT NULL, mode TEXT NOT NULL,"
        " submode TEXT NOT NULL, rst_sent TEXT NOT NULL, rst_rcvd TEXT NOT NULL, stx TEXT NOT NULL,"
        " stx_string TEXT NOT NULL, srx TEXT NOT NULL, srx_string TEXT NOT NULL, tx_pwr TEXT NOT NULL,"
        " name TEXT NOT NULL, qth TEXT NOT NULL, gridsquare TEXT NOT NULL, comment TEXT NOT NULL,"
        " notes TEXT NOT NULL, country TEXT NOT NULL, dxcc TEXT NOT NULL, sota_ref TEXT NOT NULL, pota_ref "
        "TEXT NOT NULL,"
        " wwff_ref TEXT NOT NULL, iota TEXT NOT NULL, sig TEXT NOT NULL, sig_info TEXT NOT NULL, my_sota_ref "
        "TEXT NOT NULL,"
        " my_pota_ref TEXT NOT NULL, my_wwff_ref TEXT NOT NULL, my_iota TEXT NOT NULL, my_sig TEXT NOT NULL,"
        " my_sig_info TEXT NOT NULL, station_callsign TEXT NOT NULL, my_gridsquare TEXT NOT NULL,"
        " qsl_sent TEXT NOT NULL, qslsdate TEXT NOT NULL, qsl_rcvd TEXT NOT NULL, qslrdate TEXT NOT NULL,"
        " lotw_qsl_sent TEXT NOT NULL, lotw_qslsdate TEXT NOT NULL, lotw_qsl_rcvd TEXT NOT NULL,"
        " lotw_qslrdate TEXT NOT NULL, eqsl_qsl_sent TEXT NOT NULL, eqsl_qslsdate TEXT NOT NULL,"
        " eqsl_qsl_rcvd TEXT NOT NULL, eqsl_qslrdate TEXT NOT NULL,"
        " qrzcom_qso_upload_status TEXT NOT NULL, qrzcom_qso_upload_date TEXT NOT NULL,"
        " qrzcom_qso_download_status TEXT NOT NULL, qrzcom_qso_download_date TEXT NOT NULL,"
        " clublog_qso_upload_status TEXT NOT NULL, clublog_qso_upload_date TEXT NOT NULL,"
        " app_ox62_clublog_match_date TEXT NOT NULL,"
        // Everything else its own log said, and the names of what was filled in, as JSON. Then the country by
        // Stations, NULL until it's asked, and when it may go to a site: NULL when it isn't over yet, and 0
        // for one that came in with a file.
        " fields TEXT, filled TEXT, entity TEXT, flag TEXT, lat REAL, lon REAL, send_after INTEGER);"
        "CREATE INDEX contacts_at ON contacts(at);"
        "CREATE INDEX contacts_call ON contacts(call, at);"
        "CREATE INDEX contacts_country ON contacts(ifnull(nullif(entity,''),country));"
        "CREATE INDEX contacts_new ON contacts(call) WHERE entity IS NULL;"
        // What other programs' own fields are, for the top of a file.
        "CREATE TABLE own_fields(name TEXT PRIMARY KEY, words TEXT NOT NULL) WITHOUT ROWID;"
        // Where contacts still have to go: waiting, sending, refused or unknown.
        "CREATE TABLE uploads(site TEXT NOT NULL, contact INTEGER NOT NULL, state TEXT NOT NULL,"
        " at INTEGER NOT NULL, reason TEXT NOT NULL, PRIMARY KEY(site, contact)) WITHOUT ROWID;"
        "CREATE INDEX uploads_contact ON uploads(contact);"
        // hz is 0 when only the band is known. `decoded` is when a decoder last read that very callsign.
        "CREATE TABLE heard(id INTEGER PRIMARY KEY AUTOINCREMENT, source TEXT NOT NULL,"
        " corrected INTEGER NOT NULL DEFAULT 0, decoded INTEGER NOT NULL DEFAULT 0, call TEXT NOT NULL,"
        " band TEXT NOT NULL, mode TEXT NOT NULL, hz INTEGER NOT NULL, grid TEXT NOT NULL, snr REAL, dbm "
        "REAL,"
        " signal TEXT NOT NULL DEFAULT '', name TEXT NOT NULL DEFAULT '', note TEXT NOT NULL DEFAULT '',"
        " first INTEGER NOT NULL, last INTEGER NOT NULL, times INTEGER NOT NULL DEFAULT 1, country TEXT,"
        " flag TEXT, lat REAL, lon REAL);"
        "CREATE UNIQUE INDEX heard_once ON heard(call, band, mode) WHERE source<>'you';"
        "CREATE INDEX heard_call ON heard(call);"
        "CREATE INDEX heard_last ON heard(last);"
        "CREATE INDEX heard_by_itself ON heard(last) WHERE source<>'you' AND name='' AND note='' AND "
        "corrected=0;"
        "CREATE INDEX heard_country ON heard(country);",
    },
    "FULL"};

// ---- Looking

// A row of the table as the doors give it.
void Logbook::show(json& row) {
    row["country"] = row["shown_country"];
    row.erase("shown_country");
    row["filled"] = parsed(row["filled"], json::array());
    row["sites"] = uploads.of(row);
    add_shown(row);
    add_km(row, row["my_gridsquare"], row["gridsquare"]);
}

json Logbook::contacts(const json& which) {
    json page = page_of(*db_, shown_fields, "contacts", contacts_where(which), "at", which);
    for (auto& row : page["contacts"]) show(row);
    return page;
}

json Logbook::contacts_map(const json& which) {
    Where w = contacts_where(which);
    // In SQLite the other columns come from the row that has the max().
    w.sql += " AND (gridsquare<>'' OR lat IS NOT NULL) GROUP BY call ORDER BY last DESC LIMIT 1000";
    json rows = db_->rows(
        "SELECT id, call, band, freq, mode, submode, gridsquare AS grid, my_gridsquare,"
        " rst_sent, rst_rcvd, qsl_rcvd, lat, lon, ifnull(flag,'') AS flag, max(at) AS last,"
        " count(*) AS times, sum(" +
            confirmed + ")>0 AS confirmed, " + country + " AS country, " + Uploads::fields() +
            " FROM contacts" + w.sql,
        w.values);
    for (auto& row : rows) {
        row["hz"] = hertz(row["freq"]);
        row["mode"] = mode_name(row["mode"], row["submode"]);
        row["confirmed"] = row["confirmed"] == 1;
        row["sites"] = uploads.of(row);
        add_km(row, row["my_gridsquare"], row["grid"]);
        put_on_map(row);
    }
    return rows;
}

json Logbook::contact(int64_t id) {
    json row = db_->row("SELECT " + shown_fields + " FROM contacts WHERE id=?", {id});
    if (!row.is_null()) show(row);
    return row;
}

json Logbook::summary(const json& which) {
    static const std::map<std::string, std::pair<std::string, std::string>> ways{
        {"band", {"band", "name"}},
        {"mode", {"mode||char(10)||submode", "contacts DESC, name"}},
        {"country", {country, "contacts DESC, name"}},
        {"my_reference", {my_place, "last DESC"}},
        {"day", {"strftime('%Y-%m-%d',at,'unixepoch')", "name DESC"}},
        {"month", {"strftime('%Y-%m',at,'unixepoch')", "name DESC"}},
        {"year", {"strftime('%Y',at,'unixepoch')", "name DESC"}},
    };
    const std::string by = which.value("by", "");
    const auto way = ways.find(by);
    if (way == ways.end()) throw Refused("Contacts can't be counted like that.");
    const Where w = contacts_where(which);
    json rows = db_->rows("SELECT " + way->second.first +
                              " AS name, count(*) AS contacts, count(DISTINCT call) AS calls, max(at) AS last"
                              " FROM contacts" +
                              w.sql + " GROUP BY 1 ORDER BY " + way->second.second,
                          w.values);
    if (by == "band")
        std::stable_sort(rows.begin(), rows.end(), [](const json& a, const json& b) {
            return band_start(a["name"]) < band_start(b["name"]);
        });
    if (by == "mode")
        for (auto& row : rows) {
            const std::string both = row["name"];
            const size_t line = both.find('\n');
            row["name"] = mode_name(both.substr(0, line), both.substr(line + 1));
        }
    return rows;
}

json Logbook::worked(const json& asked) {
    const AdifMode mode = adif_mode(asked.value("mode", ""));
    json all = json::object();
    for (const auto& one : asked.at("calls")) {
        const std::string call = one.at("call"), its_country = one.value("country", "");
        json values = {asked.value("band", "")};
        add_mode(values, mode);
        values.push_back(call);
        const json log = db_->row("SELECT count(*) AS times, max(at) AS last, max(CASE WHEN band=? AND " +
                                      same_mode + " THEN at END) AS last_here FROM contacts WHERE call=?",
                                  values);
        const bool new_country =
            !its_country.empty() &&
            db_->row("SELECT 1 FROM contacts WHERE " + country + "=? LIMIT 1", {its_country}).is_null();
        all[call] = {{"times", log["times"]},
                     {"last", log["last"]},
                     {"here", !log["last_here"].is_null()},
                     {"last_here", log["last_here"]},
                     {"new_country", new_country}};
    }
    return all;
}

json Logbook::bands(const std::string& list) {
    if (list != "contacts" && list != "heard") throw Refused("There's no such list.");
    std::vector<std::string> names;
    for (const auto& row : db_->rows("SELECT DISTINCT band FROM " + list + " WHERE band<>''"))
        names.push_back(row["band"]);
    std::sort(names.begin(), names.end(),
              [](const auto& a, const auto& b) { return band_start(a) < band_start(b); });
    return names;
}

// ---- Saving

json Logbook::like(const json& c, int64_t since, int64_t until) {
    json values = {c["call"], since, until, c["band"]};
    add_mode(values, {c["mode"], c["submode"]});
    values.push_back(c.value("id", int64_t{0}));
    return db_->rows("SELECT id, at FROM contacts WHERE call=? AND at>=? AND at<? AND band=? AND " +
                         same_mode + " AND id<>?",
                     values);
}

int64_t Logbook::saved_already(const json& c, Same same) {
    const int64_t since = same == Same::second ? c["at"].get<int64_t>() : minute_of(c["at"]);
    const json there = like(c, since, since + (same == Same::second ? 1 : 60));
    return there.empty() ? 0 : there[0]["id"].get<int64_t>();
}

int64_t Logbook::insert(const json& c, const json& send_after) {
    static const std::string sql =
        "INSERT INTO contacts(" + fields + "fields, filled, at, send_after) VALUES(" +
        joined(std::vector<std::string>(contact_fields().size() + 4, "?"), ",") + ")";
    json values = values_of(c);
    values.push_back(send_after);
    db_->run(sql, values);
    return db_->last_id();
}

// It waits an hour, so that a mistake can still be put right.
int64_t Logbook::insert_for(const std::vector<std::string>& sites, const json& c, bool open) {
    const int64_t id = insert(c, open ? json() : json(std::time(nullptr) + hour));
    if (Uploads::can_go(c)) uploads.wait(id, sites);
    return id;
}

// You're still on the same hill until six hours after the last contact from there. It says nothing about a
// contact from long ago.
void Logbook::fill_my_place(json& c) {
    const int64_t at = c["at"];
    if (at < std::time(nullptr) - hour) return;
    for (const char* field : my_place_fields)
        if (c[field] != "") return;
    const json last = db_->row(
        "SELECT my_sota_ref, my_pota_ref, my_wwff_ref, my_iota, my_sig, my_sig_info FROM "
        "contacts WHERE at>? AND at<=? ORDER BY at DESC, id DESC LIMIT 1",
        {at - 6 * hour, at});
    if (!last.is_null()) c.update(last);
}

int64_t Logbook::add(const json& contact, const std::vector<std::string>& sites, Same same) {
    json c = check_contact(contact, empty_contact());
    if (!contact.contains("my_reference")) fill_my_place(c);
    if (saved_already(c, same)) throw Refused("That contact is saved already.");
    Transaction all(*db_);
    const int64_t id = insert_for(sites, c, contact.value("open", false));
    all.commit();
    return id;
}

json Logbook::add_lines(const json& contacts, const std::vector<std::string>& sites, bool only_check) {
    const auto save = [&](const json& c) -> json {
        if (const int64_t there = saved_already(c))
            return {{"already", there}, {"why", "That contact is saved already."}};
        return {{"id", insert_for(sites, c, false)}};
    };
    return write_lines(
        *db_, contacts, only_check, [](const json& one) { return check_contact(one, empty_contact()); },
        save);
}

void Logbook::change(const json& change, Same same) {
    const int64_t id = change.at("id");
    json old = db_->row("SELECT id, at, " + fields + "fields, filled FROM contacts WHERE id=?", {id});
    if (old.is_null()) throw Refused(gone_meanwhile);
    old["fields"] = parsed(old["fields"], json::object());
    old["filled"] = parsed(old["filled"], json::array());
    if (const std::string sites = uploads.gone_to(old); !sites.empty())
        for (const auto& [name, value] : change.items())
            if (name != "id" && name != "open" && name != "qsl_sent" && name != "qslsdate" &&
                name != "qsl_rcvd" && name != "qslrdate")
                throw Refused("It's on " + sites + ", so it can't be changed here.");
    const json c = check_contact(change, old);
    const auto differs = [&](const char* name) { return c[name] != old[name]; };
    if ((differs("call") || differs("band") || differs("mode") || differs("submode") || differs("at")) &&
        saved_already(c, same))
        throw Refused("That contact is saved already.");

    Transaction all(*db_);
    json values = values_of(c);
    values.push_back(id);
    std::string sql =
        "UPDATE contacts SET " + joined(contact_fields(), "=?, ") + "=?, fields=?, filled=?, at=?";
    // Another callsign may be in another country.
    if (differs("call")) sql += ", entity=NULL, flag=NULL, lat=NULL, lon=NULL";
    db_->run(sql + " WHERE id=?", values);
    if (!Uploads::can_go(c)) uploads.take_out(id);
    if (!change.value("open", true))
        db_->run("UPDATE contacts SET send_after=? WHERE id=? AND send_after IS NULL",
                 {std::time(nullptr) + hour, id});
    all.commit();
}

void Logbook::remove(int64_t id) {
    Transaction all(*db_);
    if (!db_->run("DELETE FROM contacts WHERE id=?", {id})) throw Refused(gone_meanwhile);
    uploads.take_out(id);
    all.commit();
}

// Whatever was open is over by now.
void Logbook::after_start() {
    db_->run("UPDATE contacts SET send_after=? WHERE send_after IS NULL", {std::time(nullptr) + hour});
    uploads.after_start();
}

// ---- Countries

json Logbook::without_country() {
    json calls = json::array();
    // On the CB band it's no callsign.
    for (const auto& row : db_->rows("SELECT DISTINCT call FROM contacts WHERE entity IS NULL AND"
                                     " CAST(freq AS REAL) NOT BETWEEN 26.5 AND 27.95 LIMIT 100"))
        calls.push_back(row["call"]);
    const json others = heard.without_country().calls;
    for (const auto& call : others)
        if (calls.size() < 100 && std::find(calls.begin(), calls.end(), call) == calls.end())
            calls.push_back(call);
    return calls;
}

void Logbook::set_countries(const json& found) {
    Transaction all(*db_);
    for (const auto& one : found) {
        // One that's in no country gets an empty name, so it isn't asked about for ever.
        const std::string call = one.at("call"), name = one.at("name");
        db_->run("UPDATE contacts SET entity=?, flag=?, lat=?, lon=? WHERE call=? AND entity IS NULL",
                 {name, one.value("iso", ""), number_or_none(one, "lat", -90, 90),
                  number_or_none(one, "lon", -180, 180), call});
        heard.set_country(call, true, name, one);
    }
    all.commit();
}

// ---- Files

json Logbook::export_adif(const json& which) {
    Where w = contacts_where(which);
    const json total = db_->row("SELECT count(*) AS n FROM contacts" + w.sql, w.values)["n"];
    const json from = which.value("from", json());
    if (from.is_object()) {
        w.add("(at, id) > (?,?)", from.at("at"));
        w.values.push_back(from.at("id"));
    }
    w.values.push_back(exported_at_once + 1);
    json rows = db_->rows(
        "SELECT id, at, " + fields + "fields FROM contacts" + w.sql + " ORDER BY at, id LIMIT ?", w.values);
    json next;
    size_t n = 0, bytes = 0;
    while (n < rows.size() && n < exported_at_once && bytes < biggest_export) {
        const json& more = rows[n++]["fields"];
        bytes += more.is_string() ? more.get_ref<const std::string&>().size() : 0;
    }
    if (n < rows.size()) {
        rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(n), rows.end());
        next = {{"at", rows.back()["at"]}, {"id", rows.back()["id"]}};
    }
    for (auto& row : rows) row["fields"] = parsed(row["fields"], json::object());
    OwnFields own;
    for (const auto& row : db_->rows("SELECT name, words FROM own_fields")) own[row["name"]] = row["words"];
    const std::time_t now = std::time(nullptr);
    char day[16];
    std::strftime(day, sizeof day, "%Y-%m-%d", std::gmtime(&now));
    const Part part = from.is_object() ? Part::next : next.is_null() ? Part::whole : Part::first;
    return {{"name", std::string("OX62-contacts-") + day + ".adi"},
            {"text", adif_file(rows, own, now, part)},
            {"contacts", total},
            {"next", next}};
}

// Thousands of contacts take longer than systemd waits for a sign of life.
static void still_alive(size_t contacts) {
    if (contacts % 200 == 0) sd_notify(0, "WATCHDOG=1");
}

json Logbook::import_adif(const std::string& text, bool only_count) {
    json all = import_part(text, 0, 0, only_count);
    all.erase("next");
    return all;
}

json Logbook::import_part(const std::string& text, size_t from, size_t more, bool only_count) {
    if (text.size() > biggest_import) throw Refused("That file is too big. Split it up first.");
    if (more && text.size() < smallest_part) throw Refused("That part of the file is too short.");
    if (from == 0) {
        coming_ = {};
        coming_.only_count = only_count;
        coming_.newest = db_->row("SELECT ifnull(max(id),0) AS id FROM contacts")["id"];
    }
    Coming& file = coming_;
    if (from != file.next || only_count != file.only_count)
        throw Refused("A part of that file is missing. Start again.");
    file.next = from + file.reader.read(text, more);
    take(file, file.reader.log);
    file.reader.log = {};
    json answer{{"added", file.added},
                {"already", file.already},
                {"heard", file.heard},
                {"unreadable", file.unreadable},
                {"next", more ? json(file.next) : json()}};
    if (more) return answer;
    const bool none = file.added + file.already + file.heard == 0;
    coming_ = {};
    if (none) throw Refused("There are no contacts in that file.");
    return answer;
}

// All of this part is added, or nothing of it. What came with the parts before is in already, so when it ends
// here the same file brings the rest the next time.
void Logbook::take(Coming& file, const AdifLog& log) {
    Transaction all(*db_);
    size_t n = 0;
    for (const auto& c : log.contacts) {
        still_alive(++n);
        if (c["fields"].value("SWL", "") == "Y") {
            ++(heard.take_from_log(c) ? file.heard : file.already);
            continue;
        }
        const int64_t at = c["at"];
        const std::string line = json{c["call"], c["band"], c["mode"], c["submode"], minute_of(at)}.dump();
        // Two logs of the same contact are rarely more than a few minutes apart.
        int64_t nearest = 0, away = 901;
        for (const auto& one : like(c, at - 900, at + 901)) {
            const int64_t id = one["id"], apart = std::abs(one["at"].get<int64_t>() - at);
            if (id <= file.newest && !file.counted.contains(id) && apart < away) nearest = id, away = apart;
        }
        if (!file.lines.insert(line).second) {
            ++file.already;
        } else if (nearest) {
            file.counted.insert(nearest);
            ++file.already;
        } else {
            insert(c);
            ++file.added;
        }
    }
    file.unreadable += log.unreadable;
    for (const auto& [name, words] : log.own) keep_own(name, words);
    if (!file.only_count) all.commit();
}

// Two stations rarely wrote down the same minute. The mode can be called another way at a site, or only by
// its kind, so it decides between two, and only one that is certainly another mode doesn't count.
int Logbook::mark_confirmed(const std::string& site, const json& contacts) {
    static const std::set<std::string> kinds = {"", "DATA", "DIGITAL", "PHONE", "PH", "IMAGE"};
    int found = 0;
    Transaction all(*db_);
    for (const json& c : contacts) {
        still_alive(static_cast<size_t>(found) + 1);
        const auto at = time_of(c.at("qso_date"), c.at("time_on"));
        if (!at) continue;
        const std::string said = capitals(c.at("mode")), part = capitals(c.value("submode", ""));
        const AdifMode mode = adif_mode(part.empty() ? said : part);
        int64_t best = 0, away = 2 * 901;
        for (const json& one :
             db_->rows("SELECT id, at, mode, submode FROM contacts WHERE call=? AND band=? AND "
                       "at>=? AND at<?",
                       {c.at("call"), c.at("band"), *at - 900, *at + 960})) {
            const std::string its = one["mode"], its_part = one["submode"];
            const bool same = its == mode.mode && (its == "SSB" || its_part.empty() || mode.submode.empty() ||
                                                   its_part == mode.submode);
            if (!same && !kinds.contains(said)) continue;
            // At worst a minute further than one of the right mode.
            const int64_t apart = std::abs(one["at"].get<int64_t>() - *at) + (same ? 0 : 901);
            if (apart < away) best = one["id"], away = apart;
        }
        if (!best) continue;
        uploads.mark_confirmed(site, best, c.value("date", ""));
        ++found;
    }
    all.commit();
    return found;
}

void Logbook::keep_own(const std::string& name, const std::string& words) {
    db_->run("INSERT INTO own_fields VALUES(?,?) ON CONFLICT DO NOTHING", {name, words});
}

void Logbook::export_to(const std::string& file) {
    copy_to(*db_, file, "");
}

// A backup's contact, with nothing in it that couldn't come out of a file from another program.
static json contact_from_backup(const json& row) {
    std::map<std::string, std::string> log;
    const json fields = parsed(row["fields"], json::object());
    for (const auto& [name, value] : fields.items())
        if (is_field_name(name)) log[capitals(name)] = tidy(value.get<std::string>());
    for (const auto& field : contact_fields())
        if (row[field] != "") log[capitals(field)] = tidy(row[field].get<std::string>());
    json c = contact_from_log(log);
    c["filled"] = only_filled(parsed(row["filled"], json::array()));
    return c;
}

int Logbook::import_contacts(Db& theirs) {
    int added = 0;
    size_t n = 0;
    for (const auto& row : theirs.rows("SELECT * FROM contacts")) {
        still_alive(++n);
        // One that can't be read never stops the rest.
        try {
            const json c = contact_from_backup(row);
            if (saved_already(c)) continue;
            const int64_t id = insert(c, row["send_after"].is_number() ? row["send_after"] : json(0));
            uploads.import_from(theirs, row["id"], id);
            ++added;
        } catch (const json::exception& e) {
            log_warning(std::string("A contact in the backup was left out: ") + e.what());
        } catch (const Refused& e) {
            log_warning(std::string("A contact in the backup was left out: ") + e.what());
        }
    }
    return added;
}

int Logbook::import_from(const std::string& file) {
    const auto theirs = open_backup(file, logbook_layout);
    try {
        Transaction all(*db_);
        const int added = import_contacts(*theirs);
        for (const auto& row : theirs->rows("SELECT name, words FROM own_fields"))
            if (is_field_name(row["name"])) keep_own(row["name"], row["words"]);
        heard.import_from(*theirs);
        all.commit();
        return added;
    } catch (const Refused&) {
        throw;
    } catch (const std::exception& e) {
        log_warning(e.what());
        throw Refused("This file is damaged.");
    }
}
}  // namespace ox
