#pragma once
// settings.db: the settings, Memories, the secrets, and what other services have kept here.
//
// The settings are held in memory, so a knob that's turned quickly costs nothing. save() writes what changed.
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "db.hpp"
#include "list.hpp"

namespace ox {
extern const Layout settings_layout;

class Store {
public:
    Store(const List& list, std::unique_ptr<Db> db);

    const List& list() const { return list_; }

    // What everyone may see: all of them but the secrets.
    const json& settings() const { return values_; }
    // The few that go back to their start when the radio is switched off.
    json until_off() const;

    // These answer with the settings that are different now. `at_radio` is false for the web page, which may
    // not change what lets the radio send more.
    json set(const json& values, bool at_radio);
    json reset(const std::string& begins_with, bool at_radio);

    json secret(const std::string& name) const;  // null when there is none
    void set_secret(const std::string& name, const json& value);
    json secrets_set() const;  // {name: whether there is one}

    // Something another service wants back after a restart, like Radio's place. It's for that service alone
    // to understand.
    json kept(const std::string& name) const;
    void keep(const std::string& name, const json& value);

    json memories();
    json memory_add(const json& memory);  // {id, name}
    void memory_change(const json& change);
    void memory_remove(int64_t id);
    void memory_move(int64_t id, int64_t to);

    bool unsaved() const { return !unsaved_.empty(); }
    void save();
    const std::string& path() const { return db_->path(); }

    void export_to(const std::string& file, bool memories, bool passwords);
    // Refused before anything changes when the file is no good. Answers with the settings that are different
    // now, which are still to be saved. Memories and passwords come back when the file has any.
    json import_from(const std::string& file, bool at_radio);

private:
    json apply(const json& changes, bool at_radio);
    void take_out(Db& from, const std::string& table);
    void write_later(const std::string& table, const std::string& name, const json& value);

    const List& list_;
    std::unique_ptr<Db> db_;
    json values_ = json::object();
    std::map<std::string, std::string> secrets_;
    std::map<std::string, json> kept_;
    // {table, name}: the value, or nothing when it has to go.
    std::map<std::pair<std::string, std::string>, std::optional<std::string>> unsaved_;
};

// A backup file, brought up to today's layout. Refused when it's damaged or from a newer OX62.
std::unique_ptr<Db> open_backup(const std::string& file, const Layout& layout);
}  // namespace ox
