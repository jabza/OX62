#include "lists.hpp"

#include <filesystem>

#include "common/log.hpp"

namespace ox::stations {
namespace {
constexpr int64_t fewest_lines = 1000;  // the world's timetable has about 9000

ListFile open_or_nothing(const std::string& path) {
    if (!std::filesystem::exists(path)) return {};
    try {
        return open_list(path);
    } catch (const BadFile& e) {
        log_warning(path + " isn't used: " + e.what());
        return {};
    }
}
}  // namespace

std::string info(const Database& db, const std::string& key) {
    Query q(db, "SELECT value FROM info WHERE key = ?");
    return q.bind(1, key).next() ? q.text(0) : "";
}

ListFile open_list(const std::string& path) {
    ListFile f{std::make_unique<Database>(path), "", false};
    f.db->check_whole();
    Query q(*f.db, "SELECT count(*) FROM schedule");
    if (!q.next() || q.number(0) < fewest_lines) throw BadFile("there's hardly anything in it");
    f.made = info(*f.db, "made");
    return f;
}

ListFile open_newest(const std::string& of_the_system, const std::string& downloaded) {
    ListFile system = open_or_nothing(of_the_system), other = open_or_nothing(downloaded);
    other.downloaded = true;
    // An update of the system can bring a newer list than the one that was downloaded before.
    return other.db && (!system.db || other.made > system.made) ? std::move(other) : std::move(system);
}

std::unique_ptr<Database> open_towns(const std::string& path) {
    if (!std::filesystem::exists(path)) return {};
    try {
        return std::make_unique<Database>(path);
    } catch (const BadFile& e) {
        log_warning(path + " isn't used: " + e.what());
        return {};
    }
}
}  // namespace ox::stations
