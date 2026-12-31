#pragma once
// One SQLite file that a power cut can't break: its write-ahead log is always on.
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "common/bus.hpp"

struct sqlite3;
struct sqlite3_stmt;

namespace ox {
// The file isn't a database any more, or parts of it can't be read.
struct Damaged : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Layout {
    // Each step takes the file one version further. Steps only ever add tables and columns, because after
    // going back to an older OX62 that one has to work with the same logbook.
    std::vector<std::string> steps;
    // "FULL": on the card when run() returns. "NORMAL": sync_to_card() decides when.
    std::string synchronous;
};

class Db {
public:
    Db(const std::string& path, const Layout& layout);
    ~Db();
    Db(const Db&) = delete;
    Db& operator=(const Db&) = delete;

    // The answer as a list of {column: value}. Each ? in the SQL takes the next of the values.
    json rows(const std::string& sql, const json& values = json::array());
    json row(const std::string& sql, const json& values = json::array());     // the first one, or null
    int64_t run(const std::string& sql, const json& values = json::array());  // how many rows it changed
    int64_t last_id();
    void script(const std::string& sql);  // several statements, no values

    const std::string& path() const { return path_; }
    // True once the service depends on this file. Damage found after that ends the service, and the next
    // start repairs it.
    bool in_use = false;

private:
    sqlite3_stmt* prepared(const std::string& sql);
    [[noreturn]] void fail(int code);
    void close();
    std::string path_;
    sqlite3* db_ = nullptr;
    std::map<std::string, sqlite3_stmt*> statements_;
};

// All of it, or nothing when it goes out of scope without commit().
class Transaction {
public:
    explicit Transaction(Db& db) : db_(db) { db_.run("BEGIN IMMEDIATE"); }
    ~Transaction();
    void commit();

private:
    Db& db_;
    bool done_ = false;
};

// A file the radio can start with, whatever has happened to the one on the card. Throws when another program
// has it at the moment: then the service ends, and systemd starts it again. `trouble` becomes a sentence
// for the person when that took something; `subject` begins it, like "Your settings were".
std::unique_ptr<Db> open_or_repair(const std::string& path, const Layout& layout, const std::string& subject,
                                   std::string& trouble);

// The copy open_or_repair() falls back on. At most one a day. Slow, so it isn't for the loop's own thread.
void copy_for_tomorrow(const std::string& path);
// That one, and a damaged file that was put aside: they still have what was taken out since.
void forget_copies(const std::string& path);

// Has Linux write what it still holds in memory to the card. Slow as well.
void sync_to_card(const std::string& path);

// A complete copy as one file. `leave_out` is SQL that runs on the copy; nothing it deletes can be read back.
void copy_to(Db& db, const std::string& to, const std::string& leave_out);
}  // namespace ox
