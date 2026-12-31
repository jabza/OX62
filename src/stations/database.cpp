#include "database.hpp"

namespace ox::stations {
namespace {
constexpr int64_t our_mark = 0x4F583632;  // "OX62"

int64_t pragma(const Database& db, const char* sql) {
    Query q(db, sql);
    return q.next() ? q.number(0) : 0;
}
}  // namespace

Database::Database(const std::string& path) {
    sqlite3* db = nullptr;
    const int r = sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr);
    db_.reset(db);
    if (r != SQLITE_OK) throw BadFile(path + " can't be opened");
    sqlite3_db_config(db, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
    sqlite3_exec(db, "PRAGMA trusted_schema=OFF; PRAGMA query_only=ON", nullptr, nullptr, nullptr);
    if (pragma(*this, "PRAGMA application_id") != our_mark)
        throw BadFile(path + " isn't one of OX62's lists");
    if (pragma(*this, "PRAGMA user_version") != file_format) throw OtherFormat(path + " has another format");
}

void Database::check_whole() const {
    Query q(*this, "PRAGMA quick_check(1)");
    if (!q.next() || q.text(0) != "ok") throw BadFile("the file is damaged");
}

Query::Query(const Database& db, const char* sql) : db_(db.raw()) {
    if (sqlite3_prepare_v2(db_, sql, -1, &statement_, nullptr) != SQLITE_OK)
        throw BadFile(sqlite3_errmsg(db_));
}

Query& Query::bind(int n, int64_t value) {
    sqlite3_bind_int64(statement_, n, value);
    return *this;
}

Query& Query::bind(int n, const std::string& value) {
    sqlite3_bind_text(statement_, n, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    return *this;
}

bool Query::next() {
    const int r = sqlite3_step(statement_);
    if (r != SQLITE_ROW && r != SQLITE_DONE) throw BadFile(sqlite3_errmsg(db_));
    return r == SQLITE_ROW;
}

void Query::again() {
    sqlite3_reset(statement_);
}

std::string Query::text(int column) const {
    const auto* t = reinterpret_cast<const char*>(sqlite3_column_text(statement_, column));
    return t ? std::string(t, static_cast<size_t>(sqlite3_column_bytes(statement_, column))) : std::string();
}
}  // namespace ox::stations
