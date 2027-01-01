#include "reset.hpp"

#include <algorithm>
#include <filesystem>

#include "common/bus.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
namespace fs = std::filesystem;

constexpr const char* files_done = "only Settings left";

// Outside what is being emptied, so it's there until the end.
std::string note() {
    return place("/var/lib/system-copies/reset");
}

// What's in a folder, but not the folder.
void empty(const std::string& folder, const std::vector<std::string>& keep = {}) {
    std::error_code e;
    for (const auto& entry : fs::directory_iterator(folder, e))
        if (std::ranges::find(keep, entry.path().filename().string()) == keep.end())
            fs::remove_all(entry.path(), e);
    if (e) log_warning(folder + ": " + e.message());
}

// Of what System remembers, only what is about the two copies of OX62 stays.
void forget() {
    const std::string file = paths::data("system/kept.json");
    const json all = json::parse(read_file(file), nullptr, false);
    json stay = json::object();
    for (const char* name : {"versions", "trying", "firmware_unfinished", "firmware_written"})
        if (all.is_object() && all.contains(name)) stay[name] = all[name];
    fs::create_directories(fs::path(file).parent_path());
    write_file(file, stay.dump(), 0600);
}
}  // namespace

void ask_for_reset(bool everything) {
    fs::create_directories(fs::path(note()).parent_path());
    write_file(note(), everything ? "everything" : "settings", 0600);
}

void reset_files() {
    const std::string what = read_file(note());
    if (what != "everything" && what != "settings") return;
    log_info("Factory reset: " + what);
    // Networks, paired devices, and what the older version would bring back.
    empty(place("/var/lib/NetworkManager"));
    empty(place("/var/lib/bluetooth"));
    std::error_code e;
    fs::remove(paths::data("system/private-words"), e);
    for (const char* copy : {"A", "B"})
        fs::remove(place(std::string("/var/lib/system-copies/settings-") + copy + ".db"), e);
    if (what == "everything") {
        empty(place("/var/lib/ssh"));
        empty(place("/var/lib/home/ox62"));
        empty(place("/var/log/journal"));
        empty(paths::data(""), {"system"});
    } else {
        // Known web pages, MCP's connections, messages, and the copies that Settings keeps of its file.
        for (const char* folder : {"web", "mcp", "messages", "backup"}) empty(paths::data(folder));
        for (const char* old : {"settings.db.yesterday", "settings.db.broken", "settings.db.broken-wal"})
            fs::remove(paths::data(old), e);
    }
    forget();
    if (what == "everything") return settings_are_reset();
    write_file(note(), files_done, 0600);
}

bool settings_to_reset() {
    return read_file(note()) == files_done;
}

void settings_are_reset() {
    std::error_code e;
    fs::remove(note(), e);
}
}  // namespace ox::system
