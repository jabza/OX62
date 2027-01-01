#pragma once
// The two names on D-Bus, Settings and Logbook. docs/services.md says what they answer to.
#include <functional>
#include <future>
#include <map>
#include <string>
#include <vector>

#include "common/bus.hpp"
#include "logbook.hpp"
#include "store.hpp"

namespace ox {
// Where the parts of a backup are handed over: System packs what `export` leaves here, and puts a backup's
// files here before it asks for `import`.
std::string backup_file(const std::string& name);

// One that's being put back. It may have passwords in it, so it goes, whether it was any good or not.
struct BackupFile {
    explicit BackupFile(const std::string& name) : path(backup_file(name)) {}
    ~BackupFile();
    const std::string path;
};

// Has a file's changes put on the card in a thread of its own, as a slow card can take seconds.
class Syncer {
public:
    Syncer(Loop& loop, std::string path) : loop_(loop), path_(std::move(path)) {}
    void sync();

private:
    Loop& loop_;
    std::string path_;
    bool busy_ = false, again_ = false;
    std::future<void> running_;  // the last member, so it's waited for before the others go
};

class SettingsService {
public:
    SettingsService(Bus& bus, Store& store);
    ~SettingsService();  // writes what's left
    void start() { service_.start(); }

private:
    void look();
    void change();
    void memories();
    void backup();
    void tell_changed(const json& settings);
    void bring_back();
    void remember();
    void mark_rx_only();
    void save_soon();
    void save();
    void not_saved(const std::string& why);  // says it on the screen, once until it works again

    Store& store_;
    Service service_;
    Client display_;
    Syncer card_;
    Syncer folder_;  // that a file is there, or not, is only on the card once its folder is
    Loop::Id saving_ = 0;
    bool told_ = false;
    json until_off_;  // as it's written down
};

class LogbookService {
public:
    // The settings say who and where you are.
    LogbookService(Bus& bus, Logbook& logbook, const Store& settings);
    void start() { service_.start(); }

private:
    void look();
    void contacts();
    void heard();
    void files();
    void contacts_changed();
    void heard_changed();
    std::string my_grid() const { return settings_.settings().value("me.grid", ""); }
    std::vector<std::string> sites() const;  // the ones you've turned on
    json with_mine(json contact) const;
    void find_countries();
    void ask_stations(const std::string& what, const json& args, std::function<bool(const json&)> take);

    Logbook& logbook_;
    const Store& settings_;
    Service service_;
    Client stations_;
    bool stations_there_ = false, asking_ = false;
    std::map<int64_t, std::string> added_by_;  // the Linux user, for the contacts since this service started
};
}  // namespace ox
