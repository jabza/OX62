#include "db.hpp"

#include <fcntl.h>
#include <sqlite3.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "common/log.hpp"
#include "common/paths.hpp"

namespace fs = std::filesystem;

namespace ox {
namespace {
const std::string damaged_mark = ".damaged";
const std::string broken_mark = ".broken";
const std::string copy_mark = ".yesterday";

// Somebody else has the file, or there's no memory left. The file itself is fine.
struct NotNow : std::runtime_error {
    using std::runtime_error::runtime_error;
};

json value_of(sqlite3_stmt* s, int column) {
    switch (sqlite3_column_type(s, column)) {
        case SQLITE_INTEGER:
            return static_cast<int64_t>(sqlite3_column_int64(s, column));
        case SQLITE_FLOAT:
            return sqlite3_column_double(s, column);
        case SQLITE_NULL:
            return nullptr;
        default: {
            const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(s, column));
            return std::string(text ? text : "", static_cast<size_t>(sqlite3_column_bytes(s, column)));
        }
    }
}

int bind(sqlite3_stmt* s, int at, const json& v) {
    if (v.is_null()) return sqlite3_bind_null(s, at);
    if (v.is_boolean()) return sqlite3_bind_int(s, at, v.get<bool>());
    if (v.is_number_integer()) return sqlite3_bind_int64(s, at, v.get<int64_t>());
    if (v.is_number()) return sqlite3_bind_double(s, at, v.get<double>());
    const auto& text = v.get_ref<const std::string&>();
    return sqlite3_bind_text(s, at, text.data(), static_cast<int>(text.size()), SQLITE_TRANSIENT);
}

struct Reset {
    sqlite3_stmt* s;
    ~Reset() {
        sqlite3_reset(s);
        sqlite3_clear_bindings(s);
    }
};

void remove_all(const std::string& path) {
    for (const char* end : {"", "-wal", "-shm"}) fs::remove(path + end);
}

// Only the newest damaged file is kept, so they can't fill the card.
void put_aside(const std::string& path) {
    const std::string aside = path + broken_mark;
    remove_all(aside);
    for (const char* end : {"", "-wal"})
        if (fs::exists(path + end)) fs::rename(path + end, aside + end);
    remove_all(path);
    fs::remove(path + damaged_mark);
}

bool missing(const std::string& path) {
    std::error_code e;
    const auto size = fs::file_size(path, e);
    return e || size == 0;
}

// For a card that can't be written: the same data in memory, so the radio works until it's switched off.
std::unique_ptr<Db> open_in_memory(const std::string& path, const Layout& layout) {
    const std::string here = paths::run("settings/" + fs::path(path).filename().string());
    fs::create_directories(fs::path(here).parent_path());
    remove_all(here);
    // A card that can't be read either leaves nothing here, or half a file, which is damaged.
    std::error_code none;
    for (const char* end : {"", "-wal"}) fs::copy_file(path + end, here + end, none);
    try {
        return std::make_unique<Db>(here, layout);
    } catch (const Damaged&) {
        remove_all(here);
        return std::make_unique<Db>(here, layout);
    }
}
}  // namespace

Db::Db(const std::string& path, const Layout& layout) : path_(path) {
    int code = sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    try {
        if (code != SQLITE_OK) fail(code);
        sqlite3_extended_result_codes(db_, 1);
        sqlite3_busy_timeout(db_, 2000);
        // secure_delete: a password that was removed is really gone. trusted_schema: a backup may come from
        // anywhere.
        script(
            "PRAGMA trusted_schema=OFF; PRAGMA secure_delete=ON; PRAGMA journal_mode=WAL; PRAGMA "
            "synchronous=" +
            layout.synchronous);
        const json check = rows("PRAGMA quick_check(1)");
        if (check.size() != 1 || check[0]["quick_check"] != "ok") throw Damaged(path + ": " + check.dump());
        for (size_t version = row("PRAGMA user_version")["user_version"]; version < layout.steps.size();
             ++version)
            script("BEGIN IMMEDIATE;" + layout.steps[version] +
                   ";PRAGMA user_version=" + std::to_string(version + 1) + ";COMMIT");
    } catch (const Refused&) {
        close();
        throw;
    } catch (const NotNow&) {
        close();
        throw;
    } catch (const std::exception& e) {
        // Whatever else is wrong, like a table that's already there, it isn't a file to go on with.
        close();
        throw Damaged(e.what());
    }
}

void Db::close() {
    for (const auto& [sql, s] : statements_) sqlite3_finalize(s);
    sqlite3_close(db_);
}

Db::~Db() {
    close();
}

void Db::fail(int code) {
    const std::string text = path_ + ": " + sqlite3_errmsg(db_);
    switch (code & 0xff) {
        case SQLITE_CORRUPT:
        case SQLITE_NOTADB:
            if (in_use) {
                log_error(text);
                std::ofstream mark(path_ + damaged_mark);
                mark.close();
                std::_Exit(1);
            }
            throw Damaged(text);
        case SQLITE_FULL:
            log_error(text);
            throw Refused("The card is full. Make some room first.");
        case SQLITE_READONLY:
        case SQLITE_IOERR:
        case SQLITE_CANTOPEN:
            log_error(text);
            throw Refused("The card can't be written to.");
        case SQLITE_BUSY:
        case SQLITE_LOCKED:
        case SQLITE_PROTOCOL:
        case SQLITE_NOMEM:
            throw NotNow(text);
        default:
            throw std::runtime_error(text);
    }
}

sqlite3_stmt* Db::prepared(const std::string& sql) {
    const auto it = statements_.find(sql);
    if (it != statements_.end()) return it->second;
    sqlite3_stmt* s = nullptr;
    const int code = sqlite3_prepare_v2(db_, sql.c_str(), -1, &s, nullptr);
    if (code != SQLITE_OK) fail(code);
    return statements_[sql] = s;
}

json Db::rows(const std::string& sql, const json& values) {
    sqlite3_stmt* s = prepared(sql);
    const Reset reset{s};
    int at = 0, code;
    for (const auto& v : values)
        if ((code = bind(s, ++at, v)) != SQLITE_OK) fail(code);
    json all = json::array();
    while ((code = sqlite3_step(s)) == SQLITE_ROW) {
        json one = json::object();
        for (int i = 0; i < sqlite3_column_count(s); ++i) one[sqlite3_column_name(s, i)] = value_of(s, i);
        all.push_back(std::move(one));
    }
    if (code != SQLITE_DONE) fail(code);
    return all;
}

json Db::row(const std::string& sql, const json& values) {
    json all = rows(sql, values);
    return all.empty() ? json() : std::move(all[0]);
}

int64_t Db::run(const std::string& sql, const json& values) {
    rows(sql, values);
    return sqlite3_changes(db_);
}

int64_t Db::last_id() {
    return sqlite3_last_insert_rowid(db_);
}

void Db::script(const std::string& sql) {
    const int code = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, nullptr);
    if (code == SQLITE_OK) return;
    if (!sqlite3_get_autocommit(db_)) sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
    fail(code);
}

void Transaction::commit() {
    db_.run("COMMIT");
    done_ = true;
}

Transaction::~Transaction() {
    if (done_) return;
    try {
        db_.run("ROLLBACK");
    } catch (const std::exception&) {
        // SQLite has already done it by itself, as it does when the card is full.
    }
}

std::unique_ptr<Db> open_or_repair(const std::string& path, const Layout& layout, const std::string& subject,
                                   std::string& trouble) {
    const auto open = [&] {
        auto db = std::make_unique<Db>(path, layout);
        db->in_use = true;
        return db;
    };
    const std::string copy = path + copy_mark;
    const auto repair = [&] {
        put_aside(path);
        if (fs::exists(copy)) {
            fs::copy_file(copy, path);
            trouble = subject + " damaged. Yesterday's copy is back.";
            try {
                return open();
            } catch (const Damaged& e) {
                log_error(e.what());
                remove_all(path);
                fs::remove(copy);
            }
        }
        trouble = subject + " damaged, and there was no copy. It starts empty.";
        return open();
    };
    const auto without_card = [&](const std::exception& e) {
        log_error(e.what());
        trouble = "The card can't be written to. What you change is lost when you switch off.";
        return open_in_memory(path, layout);
    };
    try {
        fs::create_directories(fs::path(path).parent_path());
        try {
            if (fs::exists(path + damaged_mark)) throw Damaged(path + " was damaged while it was in use");
            if (missing(path) && fs::exists(copy)) throw Damaged(path + " is gone");
            return open();
        } catch (const Damaged& e) {
            log_error(e.what());
        }
        return repair();
    } catch (const Refused& e) {
        return without_card(e);
    } catch (const fs::filesystem_error& e) {
        return without_card(e);
    }
}

void sync_to_card(const std::string& path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return;
    ::fsync(fd);
    ::close(fd);
}

void copy_for_tomorrow(const std::string& path) {
    const std::string copy = path + copy_mark, fresh = copy + ".new";
    std::error_code none;
    const auto made = fs::last_write_time(copy, none);
    // One from the future was made while the clock was wrong.
    const auto age = fs::file_time_type::clock::now() - made;
    if (!none && age.count() >= 0 && age < std::chrono::hours(20)) return;
    fs::remove(fresh, none);
    sqlite3* db = nullptr;
    int code = sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr);
    if (code == SQLITE_OK) {
        sqlite3_busy_timeout(db, 2000);
        const std::unique_ptr<char, void (*)(void*)> sql(sqlite3_mprintf("VACUUM INTO %Q", fresh.c_str()),
                                                         sqlite3_free);
        code = sqlite3_exec(db, sql.get(), nullptr, nullptr, nullptr);
    }
    if (code != SQLITE_OK) log_warning("No copy of " + path + ": " + sqlite3_errmsg(db));
    sqlite3_close(db);
    if (code != SQLITE_OK) {
        fs::remove(fresh, none);
        return;
    }
    // In this order, so a power cut leaves the old copy or the new one, never half of one.
    sync_to_card(fresh);
    fs::rename(fresh, copy, none);
    sync_to_card(fs::path(path).parent_path().string());
}

void forget_copies(const std::string& path) {
    for (const std::string& end : {copy_mark, copy_mark + ".new"}) fs::remove(path + end);
    remove_all(path + broken_mark);
}

void copy_to(Db& db, const std::string& to, const std::string& leave_out) {
    if (!fs::is_directory(fs::path(to).parent_path())) throw Refused("There's no such folder.");
    remove_all(to);
    db.run("VACUUM INTO ?", {to});
    sqlite3* copy = nullptr;
    int code = sqlite3_open_v2(to.c_str(), &copy, SQLITE_OPEN_READWRITE, nullptr);
    if (code == SQLITE_OK)
        code = sqlite3_exec(copy, (leave_out + ";VACUUM").c_str(), nullptr, nullptr, nullptr);
    if (code != SQLITE_OK) log_error(to + ": " + sqlite3_errmsg(copy));
    sqlite3_close(copy);
    if (code != SQLITE_OK) {
        // Never hand over a copy that may still hold what had to stay out.
        remove_all(to);
        throw Refused("The copy couldn't be written.");
    }
    sync_to_card(to);
}
}  // namespace ox
