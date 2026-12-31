#pragma once
// Reading stations.db and towns.db, which tools/stations/make_stations.py makes. They are only ever read, and
// opened in such a way that a damaged file can do no harm.
#include <sqlite3.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace ox::stations {
// The format of the two files. Another one needs another OX62.
constexpr int file_format = 1;

struct BadFile : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct OtherFormat : BadFile {
    using BadFile::BadFile;
};

class Database {
public:
    // Throws BadFile when it isn't one of ours.
    explicit Database(const std::string& path);
    // Reads the whole file, so only for one that has just been downloaded. Throws BadFile when it isn't
    // whole.
    void check_whole() const;
    sqlite3* raw() const { return db_.get(); }

private:
    struct Close {
        void operator()(sqlite3* db) const { sqlite3_close(db); }
    };
    std::unique_ptr<sqlite3, Close> db_;
};

class Query {
public:
    Query(const Database& db, const char* sql);
    ~Query() { sqlite3_finalize(statement_); }
    Query(const Query&) = delete;
    Query& operator=(const Query&) = delete;

    Query& bind(int n, int64_t value);
    Query& bind(int n, const std::string& value);
    bool next();   // false after the last row
    void again();  // to ask the same with other values

    int64_t number(int column) const { return sqlite3_column_int64(statement_, column); }
    double real(int column) const { return sqlite3_column_double(statement_, column); }
    bool empty(int column) const { return sqlite3_column_type(statement_, column) == SQLITE_NULL; }
    std::string text(int column) const;

private:
    sqlite3* db_;
    sqlite3_stmt* statement_ = nullptr;
};
}  // namespace ox::stations
