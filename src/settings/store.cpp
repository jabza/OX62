#include "store.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "common/bands.hpp"
#include "common/log.hpp"

namespace ox {
namespace {
constexpr int most_memories = 100;
constexpr size_t most_kept = 256 * 1024;  // bytes of JSON for one name

const char* damaged_backup = "This file is damaged.";

int64_t check_hz(const json& hz) {
    // The top is that of the settings for a transverter.
    if (!hz.is_number() || hz.get<double>() < 1 || hz.get<double>() > 10.5e9)
        throw Refused("That isn't a frequency.");
    return static_cast<int64_t>(hz.get<double>());
}

std::string check_mode(const json& mode) {
    if (!mode.is_string() || !mode_from(mode)) throw Refused("There's no such mode.");
    return mode;
}

// "14.285 USB", for one that's saved without a name.
std::string usual_name(int64_t hz, const std::string& mode) {
    std::string digits = std::to_string(hz % 1'000'000 + 1'000'000).substr(1);
    while (digits.size() > 3 && digits.back() == '0') digits.pop_back();
    std::string name = std::to_string(hz / 1'000'000) + "." + digits + " " + mode;
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return name;
}

std::string check_name(const json& given, int64_t hz, const std::string& mode) {
    const std::string name = plain_text(given, "The name", 31);
    return name.empty() ? usual_name(hz, mode) : name;
}

void check_kept(const std::string& name, const json& value) {
    if (name.empty() || name.size() > 60) throw Refused("That name can't be used.");
    if (value.dump().size() > most_kept) throw Refused("That's too much to keep.");
}

void refuse_double(Db& db, int64_t hz, const std::string& mode, int64_t not_id) {
    const json same = db.row("SELECT name FROM memories WHERE hz=? AND mode=? AND id<>?", {hz, mode, not_id});
    if (!same.is_null()) throw Refused("Already in Memories, as " + same["name"].get<std::string>() + ".");
}
}  // namespace

const Layout settings_layout{
    {
        "CREATE TABLE settings(name TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;"
        "CREATE TABLE kept(name TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;"
        "CREATE TABLE secrets(name TEXT PRIMARY KEY, value TEXT NOT NULL) WITHOUT ROWID;"
        "CREATE TABLE memories(id INTEGER PRIMARY KEY AUTOINCREMENT, place INTEGER NOT NULL, hz INTEGER NOT "
        "NULL,"
        " mode TEXT NOT NULL, name TEXT NOT NULL, UNIQUE(hz, mode));",
    },
    "NORMAL"};

Store::Store(const List& list, std::unique_ptr<Db> db) : list_(list), db_(std::move(db)) {
    for (const auto& [name, entry] : list_.all())
        if (!list_.secret(name)) values_[name] = entry.at("start");
    for (const char* table : {"settings", "secrets", "kept"}) take_out(*db_, table);
}

// A name or value this version doesn't know stays in the file untouched, for the version that does.
void Store::take_out(Db& from, const std::string& table) {
    for (const auto& row :
         from.rows("SELECT CAST(name AS TEXT) AS name, CAST(value AS TEXT) AS value FROM " + table)) {
        const std::string name = row["name"], text = row["value"];
        const json value = json::parse(text, nullptr, false);
        if (value.is_discarded()) continue;
        if (table == "kept") {
            kept_[name] = value;
            continue;
        }
        if (!list_.all().count(name) || list_.secret(name) != (table == "secrets")) continue;
        try {
            const json checked = list_.check(name, value);
            if (table == "secrets")
                secrets_[name] = checked;
            else
                values_[name] = checked;
        } catch (const Refused& e) {
            log_warning(name + " in the file: " + e.what());
        }
    }
}

void Store::write_later(const std::string& table, const std::string& name, const json& value) {
    unsaved_[{table, name}] = value.is_null() ? std::nullopt : std::optional(value.dump());
}

json Store::apply(const json& changes, bool at_radio) {
    json after = values_, changed = json::object();
    for (const auto& [name, value] : changes.items()) {
        if (list_.secret(name)) throw Refused(name + " isn't changed like that.");
        const json checked = list_.check(name, value);
        if (checked == values_.at(name)) continue;
        const json limit = list_.at(name).value("at_radio", json(false));
        if (!at_radio && (limit == true || (limit == "off" && checked == false)))
            throw Refused("Change this at the radio.");
        after[name] = changed[name] = checked;
    }
    list_.check_together(after, changed);
    values_ = std::move(after);
    return changed;
}

json Store::set(const json& values, bool at_radio) {
    if (!values.is_object()) throw Refused("Settings are changed by name.");
    const json changed = apply(values, at_radio);
    for (const auto& [name, value] : changed.items())
        if (list_.kept(name)) write_later("settings", name, value);
    return changed;
}

json Store::reset(const std::string& begins_with, bool at_radio) {
    json starts = json::object();
    for (const auto& [name, entry] : list_.all())
        if (name.starts_with(begins_with) && !list_.secret(name)) starts[name] = entry.at("start");
    const json changed = apply(starts, at_radio);
    for (const auto& [name, start] : starts.items()) write_later("settings", name, nullptr);
    for (const auto& [name, entry] : list_.all())
        if (name.starts_with(begins_with) && list_.secret(name)) set_secret(name, nullptr);
    return changed;
}

json Store::until_off() const {
    json some = json::object();
    for (const auto& [name, value] : values_.items())
        if (!list_.kept(name)) some[name] = value;
    return some;
}

json Store::secret(const std::string& name) const {
    if (!list_.secret(name)) throw Refused(name + " isn't a secret.");
    const auto it = secrets_.find(name);
    return it == secrets_.end() ? json() : json(it->second);
}

void Store::set_secret(const std::string& name, const json& value) {
    if (!list_.secret(name)) throw Refused(name + " isn't a secret.");
    if (value.is_null() || value == "") {
        secrets_.erase(name);
        write_later("secrets", name, nullptr);
        return;
    }
    const json checked = list_.check(name, value);
    secrets_[name] = checked;
    write_later("secrets", name, checked);
}

json Store::secrets_set() const {
    json all = json::object();
    for (const auto& [name, entry] : list_.all())
        if (list_.secret(name)) all[name] = secrets_.count(name) > 0;
    return all;
}

json Store::kept(const std::string& name) const {
    const auto it = kept_.find(name);
    return it == kept_.end() ? json() : it->second;
}

void Store::keep(const std::string& name, const json& value) {
    check_kept(name, value);
    if (value.is_null())
        kept_.erase(name);
    else
        kept_[name] = value;
    write_later("kept", name, value);
}

void Store::save() {
    if (unsaved_.empty()) return;
    bool secrets = false;
    Transaction all(*db_);
    for (const auto& [key, value] : unsaved_) {
        const auto& [table, name] = key;
        secrets |= table == "secrets";
        if (value)
            db_->run(
                "INSERT INTO " + table + " VALUES(?,?) ON CONFLICT(name) DO UPDATE SET value=excluded.value",
                {name, *value});
        else
            db_->run("DELETE FROM " + table + " WHERE name=?", {name});
    }
    all.commit();
    unsaved_.clear();
    // The write-ahead log would keep the password that was there before for weeks.
    if (secrets) db_->rows("PRAGMA wal_checkpoint(TRUNCATE)");
}

// ---- Memories

json Store::memories() {
    return db_->rows("SELECT id, hz, mode, name FROM memories ORDER BY place");
}

json Store::memory_add(const json& memory) {
    const int64_t hz = check_hz(memory.at("hz"));
    const std::string mode = check_mode(memory.at("mode")),
                      name = check_name(memory.value("name", json("")), hz, mode);
    refuse_double(*db_, hz, mode, 0);
    const json now = db_->row("SELECT count(*) AS count, ifnull(max(place),0) AS last FROM memories");
    if (now["count"] >= most_memories) throw Refused("Memories is full. Delete one first.");
    db_->run("INSERT INTO memories(place, hz, mode, name) VALUES(?,?,?,?)",
             {now["last"].get<int64_t>() + 1, hz, mode, name});
    return {{"id", db_->last_id()}, {"name", name}};
}

void Store::memory_change(const json& change) {
    const json old = db_->row("SELECT * FROM memories WHERE id=?", {change.at("id").get<int64_t>()});
    if (old.is_null()) throw Refused("That memory isn't there any more.");
    const auto field = [&](const char* name) { return change.contains(name) ? change[name] : old[name]; };
    const int64_t hz = check_hz(field("hz")), id = old["id"];
    const std::string mode = check_mode(field("mode")), name = check_name(field("name"), hz, mode);
    refuse_double(*db_, hz, mode, id);
    db_->run("UPDATE memories SET hz=?, mode=?, name=? WHERE id=?", {hz, mode, name, id});
}

void Store::memory_remove(int64_t id) {
    if (!db_->run("DELETE FROM memories WHERE id=?", {id}))
        throw Refused("That memory isn't there any more.");
}

void Store::memory_move(int64_t id, int64_t to) {
    std::vector<int64_t> order;
    for (const auto& m : memories())
        if (m["id"] != id) order.push_back(m["id"]);
    if (order.size() == memories().size()) throw Refused("That memory isn't there any more.");
    order.insert(order.begin() + std::clamp<int64_t>(to, 1, std::ssize(order) + 1) - 1, id);
    Transaction all(*db_);
    for (size_t i = 0; i < order.size(); ++i)
        db_->run("UPDATE memories SET place=? WHERE id=?", {static_cast<int64_t>(i + 1), order[i]});
    all.commit();
}

// ---- Backup

std::unique_ptr<Db> open_backup(const std::string& file, const Layout& layout) {
    if (!std::filesystem::is_regular_file(file)) throw Refused("There's no backup there.");
    const std::string tables = "SELECT type, name, sql FROM sqlite_schema ORDER BY type, name";
    std::unique_ptr<Db> db;
    try {
        db = std::make_unique<Db>(file, layout);
        if (db->row("PRAGMA user_version")["user_version"] > layout.steps.size())
            throw Refused("This backup is from a newer OX62. Update first.");
        // A table of its own making could do anything when it's read, or never come to an end.
        if (db->rows(tables) != Db(":memory:", layout).rows(tables)) throw Damaged(file + ": other tables");
        return db;
    } catch (const Refused&) {
        throw;
    } catch (const std::exception& e) {
        log_warning(e.what());
        throw Refused(damaged_backup);
    }
}

void Store::export_to(const std::string& file, bool memories, bool passwords) {
    save();
    std::string leave_out;
    if (!memories) leave_out += "DELETE FROM memories;";
    if (!passwords) leave_out += "DELETE FROM secrets;";
    copy_to(*db_, file, leave_out);
}

json Store::import_from(const std::string& file, bool at_radio) {
    // Anybody can make such a file, so every value goes through the same checks as one that's typed in. All
    // of that comes first: a bad file changes nothing.
    json wanted, memories;
    std::unique_ptr<Store> theirs;
    try {
        theirs = std::make_unique<Store>(list_, open_backup(file, settings_layout));
        wanted = theirs->settings();
        memories = theirs->memories();
        for (const auto& [name, entry] : list_.all())
            if (!list_.secret(name) &&
                (!list_.kept(name) || (!at_radio && entry.value("at_radio", json(false)) != false)))
                wanted[name] = values_.at(name);
        // RX only stays on: what's plugged in today isn't what was plugged in when the backup was made.
        for (const auto& [name, entry] : list_.all())
            if (entry.value("at_radio", json()) == "off" && values_.at(name) == true) wanted[name] = true;
        list_.check_together(wanted, wanted);
        for (const auto& [name, value] : theirs->kept_) check_kept(name, value);
    } catch (const Refused&) {
        throw;
    } catch (const std::exception& e) {
        log_warning(e.what());
        throw Refused(damaged_backup);
    }
    // Without Memories in it, the ones that are here stay.
    if (!memories.empty()) {
        Transaction all(*db_);
        db_->run("DELETE FROM memories");
        for (const auto& m : memories) memory_add(m);
        all.commit();
    }
    for (const auto& [name, value] : wanted.items())
        if (list_.kept(name)) write_later("settings", name, value);
    for (const auto& [name, value] : theirs->kept_) keep(name, value);
    for (const auto& [name, value] : theirs->secrets_) set_secret(name, value);
    return apply(wanted, true);
}
}  // namespace ox
