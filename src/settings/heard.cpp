#include "heard.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#include "common/geo.hpp"
#include "common/log.hpp"
#include "list.hpp"
#include "log_rows.hpp"
#include "log_words.hpp"

namespace ox {
namespace {
constexpr int64_t most_heard = 10'000;
constexpr int64_t year_2100 = 4'102'444'800;        // the radio's own clock may not be set yet
constexpr int64_t highest_heard = 300'000'000'000;  // Hz

// What nobody has written anything to. There's an index for exactly these words.
const std::string by_itself = "source<>'you' AND name='' AND note='' AND corrected=0";

const std::string columns =
    "id, source, call, band, mode, hz, grid, snr, dbm, signal, name, note, first, last, times, "
    "ifnull(country,'') AS country, ifnull(flag,'') AS flag, lat, lon, "
    // On that band and in that mode, in Contacts. LSB and USB are one mode there.
    "EXISTS(SELECT 1 FROM contacts AS c WHERE c.call=heard.call AND c.band=heard.band AND "
    "(c.submode=upper(heard.mode) OR (c.submode='' AND c.mode=upper(heard.mode)) OR "
    "(c.mode='SSB' AND heard.mode IN('SSB','USB','LSB')))) AS contacted";

Where heard_where(const json& which) {
    Where w = where(which, "last", "country", {"call", "country", "grid", "name", "note"});
    if (const std::string mode = which.value("mode", ""); !mode.empty())
        w.add("? IN(mode, CASE WHEN mode IN('USB','LSB') THEN 'SSB' END)", log_mode(mode));
    if (const std::string source = which.value("source", ""); !source.empty()) w.add("source=?", source);
    return w;
}

// Each mode has its own measure: a decoder knows how far above the noise it was, the radio how strong.
std::string strength(const json& snr, const json& dbm, int64_t hz) {
    if (!snr.is_null()) {
        const auto db = std::lround(snr.get<double>());
        return (db > 0 ? "+" : "") + std::to_string(db) + " dB";
    }
    if (dbm.is_null()) return "";
    // S9 is -73 dBm on shortwave and -93 above it, and an S unit is 6 dB.
    const double over = dbm.get<double>() - (hz < 30'000'000 ? -73 : -93);
    if (over >= 10) return "S9+" + std::to_string(static_cast<int>(over / 10) * 10);
    return "S" + std::to_string(std::clamp(static_cast<int>(std::floor(9 + over / 6)), 0, 9));
}

json snr_of(const json& entry) {
    return number_or_none(entry, "snr", -100, 200);
}
json dbm_of(const json& entry) {
    return number_or_none(entry, "dbm", -200, 100);
}

// As it's kept, before anything is known. With `id` and the country these are all the columns.
const json& empty_row() {
    static const json empty = {{"source", "you"}, {"corrected", 0}, {"decoded", 0}, {"call", ""},
                               {"band", ""},      {"mode", ""},     {"hz", 0},      {"grid", ""},
                               {"snr", nullptr},  {"dbm", nullptr}, {"signal", ""}, {"name", ""},
                               {"note", ""},      {"first", 0},     {"last", 0},    {"times", 1}};
    return empty;
}
const std::vector<std::string>& kept_columns() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> all;
        for (const auto& [name, value] : empty_row().items()) all.push_back(name);
        return all;
    }();
    return names;
}

void set_call(json& row, const json& given) {
    if (!given.contains("call")) return;
    row["call"] = check_name(given["call"]);
    if (row["call"] == "") throw Refused("Add a callsign or a name first.");
}
void set_words(json& row, const json& given) {
    if (given.contains("name")) row["name"] = plain_text(given["name"], "The name", 60);
    if (given.contains("note")) row["note"] = plain_text(given["note"], "The note", 250);
}

// What a person wrote down, with the same rules and words as for a contact.
json checked(const json& given, const json& old) {
    if (!given.is_object()) throw Refused("That isn't an entry.");
    json row = old;
    set_call(row, given);
    if (row["call"] == "") throw Refused("Add a callsign or a name first.");
    const bool is_new = old["call"] == "";
    if (is_new || given.contains("at") || given.contains("qso_date") || given.contains("time_on")) {
        const Written when = given_time(given, is_new ? Written{} : written(old["last"]));
        row["first"] = row["last"] = time_of(when.date, when.time).value_or(0);
    }
    if (const auto frequency = given_frequency(given, false))
        row["hz"] = frequency->hz, row["band"] = frequency->band;
    if (row["hz"] == 0 && row["band"] == "") throw Refused("Add the frequency first.");
    if (is_new || given.contains("mode")) {
        const AdifMode mode = given_mode(given.value("mode", ""));
        row["mode"] = mode_name(mode.mode, mode.submode);
    }
    if (given.contains("signal")) row["signal"] = plain_text(given["signal"], "The signal", 12);
    if (given.contains("grid")) row["grid"] = check_grid(given["grid"]);
    set_words(row, given);
    return row;
}

// A row of the table as the doors give it.
void show(json& row, const std::string& my_grid) {
    row["strength"] = strength(row["snr"], row["dbm"], row["hz"]);
    row["contacted"] = row["contacted"] == 1;
    row.erase("snr");
    row.erase("dbm");
    add_km(row, my_grid, row["grid"]);
    put_on_map(row);
}

// One corrected to a callsign that has a row already: they're the same station, and what was written to this
// one counts.
void join(json& row, const json& other) {
    if (other["last"] > row["last"])
        for (const char* name : {"last", "hz", "snr", "dbm"}) row[name] = other[name];
    row["first"] = std::min(row["first"].get<int64_t>(), other["first"].get<int64_t>());
    row["times"] = row["times"].get<int64_t>() + other["times"].get<int64_t>();
    if (other["grid"] != "") row["grid"] = other["grid"];
    for (const char* name : {"name", "note"})
        if (row[name] == "") row[name] = other[name];
    row["corrected"] = other["corrected"];
    row["decoded"] = other["decoded"];
}
}  // namespace

// ---- Looking

json Heard::list(const json& which, const std::string& my_grid) {
    json page = page_of(db_, columns, "heard", heard_where(which), "last", which);
    for (auto& row : page["heard"]) show(row, my_grid);
    return page;
}

json Heard::map(const json& which, const std::string& my_grid) {
    Where w = heard_where(which);
    w.sql += " AND (grid<>'' OR lat IS NOT NULL) ORDER BY last DESC LIMIT 1000";
    json rows = db_.rows("SELECT " + columns + " FROM heard" + w.sql, w.values);
    for (auto& row : rows) show(row, my_grid);
    return rows;
}

// ---- What the decoders read

int Heard::add(const json& entries, const std::string& source) {
    if (entries.size() > 1000) throw Refused("That's too many at once.");
    // A decoder writes these all day, and nobody minds losing the last few when the power goes. So they don't
    // wait for the card, as what a person writes does.
    struct Quicker {
        Db& db;
        explicit Quicker(Db& d) : db(d) { db.script("PRAGMA synchronous=NORMAL"); }
        ~Quicker() { db.script("PRAGMA synchronous=FULL"); }
    } quicker(db_);
    Transaction all(db_);
    int kept = 0;
    std::string wrong;
    for (const auto& entry : entries) {
        try {
            hear(entry, source);
            ++kept;
        } catch (const json::exception& e) {
            wrong = e.what();
        } catch (const Refused& e) {
            wrong = e.what();
        }
    }
    if (!wrong.empty()) log_warning("Heard: left some out. " + wrong);
    db_.run("DELETE FROM heard WHERE id IN(SELECT id FROM heard WHERE " + by_itself +
                " ORDER BY last DESC LIMIT -1 OFFSET ?)",
            {most_heard});
    all.commit();
    return kept;
}

void Heard::hear(const json& entry, const std::string& source) {
    const int64_t now = std::time(nullptr);
    const std::string call = check_call(entry.at("call")), grid = entry.value("grid", "");
    const int64_t hz = entry.at("hz"), time = std::min(entry.value("time", now), now);
    if (hz <= 0 || hz > highest_heard || time <= 0) throw Refused("No frequency or time.");
    db_.run(
        "INSERT INTO heard(source, call, band, mode, hz, grid, snr, dbm, first, last, decoded)"
        " VALUES(?,?,?,?,?,?,?,?,?,?,?) ON CONFLICT(call, band, mode) WHERE source<>'you' DO UPDATE SET"
        " source=excluded.source, hz=excluded.hz, snr=excluded.snr, dbm=excluded.dbm,"
        " grid=CASE excluded.grid WHEN '' THEN grid ELSE excluded.grid END, first=min(first,excluded.first),"
        " last=max(last,excluded.last), decoded=max(decoded,excluded.decoded), times=times+1",
        {source, call, log_band(hz), log_mode(plain_text(entry.at("mode"), "The mode", 20)), hz,
         grid_position(grid) ? grid : "", snr_of(entry), dbm_of(entry), time, time, time});
}

// ---- What a person writes

int64_t Heard::same_entry(const json& row) {
    const int64_t minute = minute_of(row["last"]);
    // Outside the ham bands a station can be on two frequencies at once.
    const json same = db_.row(
        "SELECT id FROM heard WHERE source='you' AND call=? AND band=? AND mode=? AND last>=? AND last<? AND"
        " (band<>'' OR hz=?) AND id<>?",
        {row["call"], row["band"], row["mode"], minute, minute + 60, row["hz"], row.value("id", int64_t{0})});
    return same.is_null() ? 0 : same["id"].get<int64_t>();
}

int64_t Heard::insert(const json& row) {
    std::string marks;
    json values = json::array();
    for (const auto& name : kept_columns()) {
        marks += marks.empty() ? "?" : ",?";
        values.push_back(row.at(name));
    }
    db_.run("INSERT INTO heard(" + joined(kept_columns(), ", ") + ") VALUES(" + marks + ")", values);
    return db_.last_id();
}

json Heard::write(const json& entries, bool only_check) {
    const auto save = [this](const json& row) -> json {
        if (const int64_t there = same_entry(row))
            return {{"already", there}, {"why", "That entry is saved already."}};
        return {{"id", insert(row)}};
    };
    return write_lines(
        db_, entries, only_check, [](const json& entry) { return checked(entry, empty_row()); }, save);
}

// What a decoder read stays as it is, apart from the callsign, which it can have wrong.
static json corrected(const json& change, const json& old) {
    for (const auto& [name, value] : change.items())
        if (name != "id" && name != "call" && name != "name" && name != "note")
            throw Refused("The radio measured this.");
    json row = old;
    set_call(row, change);
    set_words(row, change);
    if (row["call"] != old["call"]) row["corrected"] = 1, row["decoded"] = 0;
    return row;
}

void Heard::change(const json& change) {
    const std::string kept = "SELECT id, " + joined(kept_columns(), ", ") + " FROM heard WHERE ";
    const json old = db_.row(kept + "id=?", {change.at("id")});
    if (old.is_null()) throw Refused("That entry isn't there any more.");
    const bool yours = old["source"] == "you";
    json row = yours ? checked(change, old) : corrected(change, old);
    const auto differs = [&](const char* name) { return row[name] != old[name]; };
    if (yours &&
        (differs("call") || differs("band") || differs("hz") || differs("mode") || differs("last")) &&
        same_entry(row))
        throw Refused("That entry is saved already.");

    Transaction all(db_);
    if (!yours && differs("call")) {
        const json other = db_.row(kept + "source<>'you' AND call=? AND band=? AND mode=?",
                                   {row["call"], row["band"], row["mode"]});
        if (!other.is_null()) {
            join(row, other);
            db_.run("DELETE FROM heard WHERE id=?", {other["id"]});
        }
    }
    json values = json::array();
    for (const auto& name : kept_columns()) values.push_back(row[name]);
    values.push_back(old["id"]);
    std::string sql = "UPDATE heard SET " + joined(kept_columns(), "=?, ") + "=?";
    // Another station may be in another country, and so may one that isn't on a ham band any more.
    if (differs("call") || differs("band")) sql += ", country=NULL, flag=NULL, lat=NULL, lon=NULL";
    db_.run(sql + " WHERE id=?", values);
    all.commit();
}

void Heard::remove(int64_t id) {
    if (!db_.run("DELETE FROM heard WHERE id=?", {id})) throw Refused("That entry isn't there any more.");
}

json Heard::clear(bool only_count) {
    json counts =
        db_.row("SELECT count(CASE WHEN " + by_itself + " THEN 1 END) AS deleted, count(CASE WHEN NOT(" +
                by_itself + ") THEN 1 END) AS stay FROM heard");
    if (!only_count) db_.run("DELETE FROM heard WHERE " + by_itself);
    return counts;
}

// ---- Files

bool Heard::take_from_log(const json& c) {
    json row = empty_row();
    row["call"] = c["call"];
    row["band"] = c["band"];
    row["mode"] = mode_name(c["mode"], c["submode"]);
    row["hz"] = hertz(c["freq"]);
    row["grid"] = c["gridsquare"];
    row["signal"] = c["rst_sent"] == "" ? c["rst_rcvd"] : c["rst_sent"];
    row["name"] = c["name"];
    row["note"] = c["notes"] == "" ? c["comment"] : c["notes"];
    row["first"] = row["last"] = c["at"];
    if (same_entry(row)) return false;
    insert(row);
    return true;
}

// Anybody can have made that file. What can't be is Refused, and then only that row is left out.
static json row_from(const json& theirs) {
    json row = empty_row();
    for (const auto& [name, value] : row.items()) value = theirs.at(name);
    const bool yours = row["source"] == "you";
    const int64_t hz = row["hz"], first = row["first"], last = row["last"], times = row["times"];
    if (!yours && row["source"] != "digital" && row["source"] != "morse") throw Refused("No source.");
    if (hz < 0 || hz > highest_heard || (!yours && (hz == 0 || first <= 0)) || last < first ||
        last > year_2100 || times < 1)
        throw Refused("No frequency or time.");
    row["call"] = check_name(row["call"]);
    if (row["call"] == "") throw Refused("No name.");
    const std::string band = row["band"];
    row["band"] = hz ? log_band(hz) : band_start(band) ? band : "";
    row["mode"] = plain_text(row["mode"], "The mode", 20);
    if (!grid_position(row["grid"])) row["grid"] = "";
    row["snr"] = snr_of(row);
    row["dbm"] = dbm_of(row);
    row["signal"] = plain_text(row["signal"], "The signal", 60);
    set_words(row, json(row));
    row["corrected"] = row["corrected"] == 1 ? 1 : 0;
    row["decoded"] = std::clamp<int64_t>(row["decoded"], 0, year_2100);
    return row;
}

void Heard::import_from(Db& theirs) {
    for (const auto& one :
         theirs.rows("SELECT * FROM heard ORDER BY source='you' DESC, last DESC LIMIT 20000")) {
        json row;
        try {
            row = row_from(one);
        } catch (const json::exception&) {
            continue;
        } catch (const Refused&) {
            continue;
        }
        const bool here =
            row["source"] == "you"
                ? same_entry(row) != 0
                : !db_.row("SELECT 1 FROM heard WHERE source<>'you' AND call=? AND band=? AND mode=?",
                           {row["call"], row["band"], row["mode"]})
                       .is_null();
        if (!here) insert(row);
    }
}

// ---- Countries

Heard::Unknown Heard::without_country() {
    Unknown all;
    for (const auto& row :
         db_.rows("SELECT DISTINCT call, band<>'' AS ham FROM heard WHERE country IS NULL LIMIT 100"))
        (row["ham"] == 1 && is_callsign(row["call"]) ? all.calls : all.names).push_back(row["call"]);
    return all;
}

void Heard::set_country(const std::string& call, bool by_callsign, const std::string& country,
                        const json& found) {
    const char* which = !is_callsign(call) ? "" : by_callsign ? " AND band<>''" : " AND band=''";
    db_.run(std::string("UPDATE heard SET country=?, flag=?, lat=?, lon=? WHERE call=? AND country IS NULL") +
                which,
            {country, found.value("iso", ""), number_or_none(found, "lat", -90, 90),
             number_or_none(found, "lon", -180, 180), call});
}
}  // namespace ox
