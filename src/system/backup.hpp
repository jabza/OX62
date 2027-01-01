#pragma once
// Backups: one file with the settings, and whatever else the settings say, on the card or a USB stick.
//
// The file is a tar with about.json first, which says what the rest is and has a checksum of each part.
// Settings and the Logbook make and read their own parts.
#include <functional>
#include <string>
#include <vector>

#include "common/settings.hpp"
#include "kept.hpp"
#include "screen.hpp"
#include "tar.hpp"
#include "work.hpp"

namespace ox::system {
class Backup {
public:
    Backup(Bus& bus, Settings& settings, Kept& kept, Screen& screen, std::string version,
           std::function<void()> changed, std::function<void()> restart);

    json list() const;  // {files: [{id, where, name, time, version, contents, bytes}], job, result}
    void save();
    // Refuses a file that isn't right before anything is changed. Then keeps one of how it is now, and
    // restarts at the end.
    void bring_back(const std::string& id, bool at_radio);
    void remove(const std::string& id);
    // One that the Web server has put in /run/ox62/web.
    void add(const std::string& name);

private:
    struct What {
        bool memories, logbook, passwords;
    };
    void collect(What what, std::function<void(std::vector<TarFile>)> done);  // nothing when it couldn't
    void put_together(What what, std::vector<TarFile> parts, const std::string& where,
                      std::function<void(const Answer&)> done);
    void put_back(const std::vector<TarFile>& parts, bool at_radio, const std::string& day);
    void look_again();
    void begin(const char* what);
    void finish(const char* what, bool ok, const std::string& words);
    std::string name_of(const std::string& id) const;

    Loop& loop_;
    Settings& settings_;
    Kept& kept_;
    Screen& screen_;
    const std::string version_;
    std::function<void()> changed_, restart_;
    Client settings_service_, logbook_;
    Work work_, looking_;
    Progress progress_;
    json files_ = json::array();
    std::string stick_;
    bool look_after_ = false;
};
}  // namespace ox::system
