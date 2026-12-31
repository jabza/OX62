#include "faults.hpp"

#include <sys/epoll.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <systemd/sd-journal.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <sstream>

#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
namespace fs = std::filesystem;
constexpr int lines_kept = 200;
constexpr size_t reports_kept = 10, saved_kept = 3, bytes_kept = 5 << 20;
constexpr size_t longest_line = 2000, longest_note = 200;
// In a report that somebody asked for. With these it's made in less than a second, and is less than half a
// megabyte.
constexpr size_t most_lines = 2500, most_starts = 5;
constexpr const char* by_hand = "saved";  // where the others have a service's name

std::string words_file() {
    return paths::data("system/private-words");
}
std::string folder() {
    return paths::data("faults");
}

char lower(char c) {
    return char(std::tolower(static_cast<unsigned char>(c)));
}
bool in_a_word(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || (c & 0x80);
}

void remove_word(std::string& text, const std::string& word) {
    const auto same = [](char a, char b) { return lower(a) == lower(b); };
    const bool alone = word.size() <= 3;
    for (size_t at = 0;;) {
        const auto it = std::search(text.begin() + long(at), text.end(), word.begin(), word.end(), same);
        if (it == text.end()) return;
        at = size_t(it - text.begin());
        const size_t end = at + word.size();
        if (alone && ((at && in_a_word(text[at - 1])) || (end < text.size() && in_a_word(text[end])))) {
            ++at;
            continue;
        }
        text.replace(at, word.size(), "[removed]");
        at += 9;
    }
}

// How they are called on the screen. The four of Online are one program.
std::string part_name(const std::string& unit) {
    static const std::map<std::string, std::string> names = {
        {"radio", "The radio part"},   {"display", "The screen"},
        {"stations", "Station names"}, {"digital", "Digital modes"},
        {"antenna", "Antenna check"},  {"online", "Online"},
        {"web", "The web page"},       {"mcp", "MCP"},
        {"usb", "The USB cable"},
    };
    const std::string name = unit.starts_with("ox62-") ? unit.substr(5) : unit;
    if (const auto it = names.find(name); it != names.end()) return it->second;
    std::string out = name;
    if (!out.empty()) out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

std::string env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

std::string why() {
    const std::string result = env("MONITOR_SERVICE_RESULT"), status = env("MONITOR_EXIT_STATUS");
    if (result == "watchdog") return "It hung";
    if (result == "signal" || result == "core-dump") return "It crashed (" + status + ")";
    if (result == "oom-kill") return "It used too much memory";
    if (result == "exit-code") return "It gave up (" + status + ")";
    return result.empty() ? "It stopped" : "It stopped (" + result + ")";
}

std::string system_version() {
    std::istringstream file(read_file(place("/etc/os-release")));
    for (std::string line; std::getline(file, line);)
        if (line.starts_with("VERSION_ID=")) {
            std::erase(line, '"');
            return line.substr(11);
        }
    return OX62_VERSION;
}

struct CloseLog {
    void operator()(sd_journal* j) const { sd_journal_close(j); }
};
using Log = std::unique_ptr<sd_journal, CloseLog>;

Log open_log() {
    sd_journal* j = nullptr;
    sd_journal_open(&j, SD_JOURNAL_LOCAL_ONLY | SD_JOURNAL_SYSTEM);
    return Log(j);
}

std::string field(sd_journal* j, const char* name) {
    const void* data = nullptr;
    size_t size = 0;
    if (sd_journal_get_data(j, name, &data, &size) < 0) return "";
    const size_t head = std::string(name).size() + 1;
    return {static_cast<const char*>(data) + head, std::min(size - head, longest_line)};
}

std::vector<LogLine> newest(sd_journal* j, size_t most, bool only_this_start) {
    sd_id128_t this_start{};
    sd_id128_get_boot(&this_start);
    std::vector<LogLine> lines;
    std::set<std::string> starts;
    sd_journal_seek_tail(j);
    while (lines.size() < most && sd_journal_previous(j) > 0) {
        uint64_t since_start = 0, time = 0;
        sd_id128_t start{};
        if (sd_journal_get_monotonic_usec(j, &since_start, &start) < 0 ||
            sd_journal_get_realtime_usec(j, &time) < 0)
            continue;
        if (only_this_start && !sd_id128_equal(start, this_start)) break;
        char id[SD_ID128_STRING_MAX];
        starts.insert(sd_id128_to_string(start, id));
        if (starts.size() > most_starts) break;
        lines.push_back({id, double(since_start) / 1e6, int64_t(time / 1'000'000),
                         field(j, "SYSLOG_IDENTIFIER"), field(j, "MESSAGE")});
    }
    return lines;
}

// What one service wrote since the radio was switched on. Earlier starts usually had another reason.
std::vector<LogLine> lines_of(const std::string& unit) {
    const Log j = open_log();
    if (!j) return {};
    sd_journal_add_match(j.get(), ("_SYSTEMD_UNIT=" + unit + ".service").c_str(), 0);
    return newest(j.get(), lines_kept, true);
}

// What our services, the sound's and Linux itself wrote, and what systemd says about them. Not what the
// network's programs wrote: that is full of names and addresses.
std::vector<LogLine> latest_lines() {
    const Log j = open_log();
    if (!j) return {};
    const auto also = [&](const std::string& match) { sd_journal_add_match(j.get(), match.c_str(), 0); };
    for (const char* unit : {"radio", "settings", "sound", "display", "stations", "digital", "morse",
                             "scanner", "antenna", "online", "web", "mcp", "usb", "system"})
        also(std::string("_SYSTEMD_UNIT=ox62-") + unit + ".service");
    for (const char* unit : {"pipewire", "wireplumber"})
        also(std::string("_SYSTEMD_UNIT=") + unit + ".service");
    sd_journal_add_disjunction(j.get());
    also("_PID=1");
    for (const char level : {'0', '1', '2', '3', '4'}) also(std::string("PRIORITY=") + level);
    sd_journal_add_disjunction(j.get());
    also("_TRANSPORT=kernel");
    for (const char level : {'0', '1', '2', '3', '4'}) also(std::string("PRIORITY=") + level);
    return newest(j.get(), most_lines, false);
}

std::string as_time(int64_t seconds) {
    const time_t t = seconds;
    tm utc{};
    gmtime_r(&t, &utc);
    char out[40];
    std::strftime(out, sizeof out, "%Y-%m-%d %H:%M:%S UTC", &utc);
    return out;
}

std::string after(const std::string& text, const std::string& name) {
    const size_t at = text.find(name + ": ");
    if (at == std::string::npos) return "";
    const size_t start = at + name.size() + 2;
    return text.substr(start, text.find('\n', start) - start);
}

// Newest first, as their names begin with the time.
std::vector<std::string> report_files() {
    std::vector<std::string> out;
    std::error_code e;
    for (const auto& entry : fs::directory_iterator(folder(), e))
        if (entry.path().extension() == ".txt") out.push_back(entry.path().filename());
    std::ranges::sort(out, std::greater());
    return out;
}

bool saved_by_hand(const std::string& name) {
    return name.ends_with(std::string("-") + by_hand + ".txt");
}

// The two kinds don't push each other out: whoever saves ten in a row must not lose the report about a crash.
void remove_old() {
    size_t crashes = 0, saved = 0, bytes = 0;
    std::error_code e;
    for (const auto& name : report_files()) {
        const auto size = fs::file_size(folder() + "/" + name, e);
        bytes += e ? 0 : size;
        const bool too_many = saved_by_hand(name) ? ++saved > saved_kept : ++crashes > reports_kept;
        if (too_many || bytes > bytes_kept) fs::remove(folder() + "/" + name, e);
    }
}

bool address_sign(char c) {
    return std::isxdigit(static_cast<unsigned char>(c)) || c == ':' || c == '.';
}

// 192.168.1.5, 00:11:22:33:44:55 and fe80::1, but not a time or a version.
bool is_address(const std::string& s) {
    const auto dots = std::ranges::count(s, '.'), colons = std::ranges::count(s, ':');
    if (colons >= 5 || (colons >= 2 && s.find("::") != std::string::npos)) return true;
    return !colons && dots == 3 && s.find_first_not_of("0123456789.") == std::string::npos;
}

std::string without_addresses(const std::string& text) {
    std::string out;
    for (size_t at = 0; at < text.size();) {
        size_t end = at;
        while (end < text.size() && address_sign(text[end])) ++end;
        // A full stop or a colon behind it belongs to the sentence.
        size_t last = end;
        while (last > at && (text[last - 1] == '.' ||
                             (text[last - 1] == ':' && !(last - at > 1 && text[last - 2] == ':'))))
            --last;
        // 192.168.1.5:80, where only the port may stay.
        const std::string whole = text.substr(at, last - at), host = whole.substr(0, whole.find(':'));
        if (std::ranges::count(whole, ':') == 1 && is_address(host)) last = at + host.size();
        const bool alone = (!at || !in_a_word(text[at - 1])) && (end == text.size() || !in_a_word(text[end]));
        if (alone && last > at && is_address(text.substr(at, last - at))) {
            out += "[address]";
            at = last;
        } else if (end > at) {
            out.append(text, at, end - at);
            at = end;
        } else {
            out += text[at++];
        }
    }
    return out;
}

// The head of a report, its log without anything private, and the file. Its id comes back.
std::string write_report(const std::string& of, const std::string& part, const std::string& why,
                         const std::vector<LogLine>& log, const std::string& no_words) {
    const json words = json::parse(read_file(words_file()), nullptr, false);
    const auto known = words.is_array() ? words.get<std::vector<std::string>>() : std::vector<std::string>();
    const int64_t now = time(nullptr);
    const std::string uptime = read_line(place("/proc/uptime"));
    std::string text = "Part: " + part + "\nWhy: " + without_addresses(without_words(why, known)) +
                       "\nWhen: " + as_time(now) + "\nSwitched on: " + uptime.substr(0, uptime.find('.')) +
                       " seconds before\nVersion: " + system_version() + "\n\n";
    // Without knowing what is private, nothing of the log can be kept.
    text += words.is_array() ? without_addresses(without_words(as_text(log), known)) : no_words;
    std::string id = as_time(now).substr(0, 19);
    std::erase(id, ':');
    std::ranges::replace(id, ' ', '-');
    id += "-" + of;
    fs::create_directories(folder());
    const std::string file = folder() + "/" + id + ".txt";
    write_file(file, text, 0640);
    // System belongs to root, but the web server shows these.
    struct stat s {};
    if (stat(folder().c_str(), &s) == 0 && chown(file.c_str(), uid_t(-1), s.st_gid))
        log_warning("The report can't be shown");
    remove_old();
    return id;
}
}  // namespace

std::string without_words(const std::string& text, const std::vector<std::string>& words) {
    std::vector<std::string> all;
    for (const auto& word : words) {
        if (word.size() < 2) continue;
        all.push_back(word);
        const std::string as_json = json(word).dump(-1, ' ', false, json::error_handler_t::replace);
        if (as_json.size() != word.size() + 2) all.push_back(as_json.substr(1, as_json.size() - 2));
        const bool grid = word.size() >= 6 && std::isalpha(static_cast<unsigned char>(word[0])) &&
                          std::isalpha(static_cast<unsigned char>(word[1])) &&
                          std::isdigit(static_cast<unsigned char>(word[2])) &&
                          std::isdigit(static_cast<unsigned char>(word[3])) && word.size() <= 8;
        if (grid) all.push_back(word.substr(0, 4));
    }
    // The longest first, or a short one could leave the end of a long one behind.
    std::ranges::stable_sort(all, std::greater(), &std::string::size);
    std::string out = text;
    for (const auto& word : all) remove_word(out, word);
    return out;
}

void keep_private_words(const std::vector<std::string>& words) {
    const std::string all = json(words).dump(-1, ' ', false, json::error_handler_t::replace);
    fs::create_directories(fs::path(words_file()).parent_path());
    if (all != read_file(words_file())) write_file(words_file(), all, 0600);
}

int report_fault(const std::string& unit) {
    if (unit.empty() || unit.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos)
        return 1;
    write_report(unit, part_name(unit), why(), lines_of(unit),
                 "It stopped before the radio knew what is private, so its log isn't here.\n");
    return 0;
}

std::string as_text(const std::vector<LogLine>& newest_first) {
    if (newest_first.empty()) return "Nothing was written.\n";
    std::string out;
    for (auto end = newest_first.begin(); end != newest_first.end();) {
        const std::string start = end->start;
        const auto begin =
            std::find_if(end, newest_first.end(), [&](const LogLine& l) { return l.start != start; });
        if (end != newest_first.begin()) out += "\nBefore that, until " + as_time(end->time) + ":\n";
        for (auto it = begin; it != end;) {
            --it;
            char time[30];
            std::snprintf(time, sizeof time, "%10.3f ", it->seconds);
            out += time + it->from + ": " + it->text + "\n";
        }
        end = begin;
    }
    return out;
}

std::string Faults::save(const std::string& note) {
    size_t end = std::min(note.size(), longest_note);
    while (end && end < note.size() && (note[end] & 0xc0) == 0x80) --end;  // not in the middle of a letter
    std::string why = note.substr(0, end);
    std::ranges::replace_if(why, [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
    return write_report(by_hand, "Saved by hand", why.empty() ? "No note" : why, latest_lines(),
                        "The radio doesn't know yet what is private, so its log isn't here.\n");
}

Faults::Faults(Loop& loop, Screen& screen, std::function<void()> changed)
    : loop_(loop), screen_(screen), changed_(std::move(changed)) {
    std::error_code e;
    fs::create_directories(folder(), e);
    remove_old();
    look();
    notify_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (inotify_add_watch(notify_, folder().c_str(), IN_MOVED_TO | IN_DELETE) < 0) return;
    loop_.watch(notify_, EPOLLIN, [this](uint32_t) {
        char events[4096];
        while (read(notify_, events, sizeof events) > 0) {
        }
        const json before = reports_;
        look();
        if (reports_ == before) return;
        changed_();
        if (!reports_.empty() && (before.empty() || reports_[0]["id"] > before[0]["id"]) &&
            !saved_by_hand(reports_[0]["id"].get<std::string>() + ".txt"))
            screen_.tell(reports_[0]["part"].get<std::string>() + " stopped and has restarted.", "warn");
    });
}

Faults::~Faults() {
    if (notify_ >= 0) close(notify_);
}

void Faults::look() {
    reports_ = json::array();
    for (const auto& name : report_files()) {
        const std::string text = read_file(folder() + "/" + name);
        tm t{};
        const char* end = strptime(after(text, "When").c_str(), "%Y-%m-%d %H:%M:%S", &t);
        reports_.push_back({{"id", name.substr(0, name.size() - 4)},
                            {"time", end ? json(int64_t(timegm(&t))) : json()},
                            {"part", after(text, "Part")},
                            {"why", after(text, "Why")},
                            {"version", after(text, "Version")},
                            {"bytes", text.size()}});
    }
}

std::string Faults::text(const std::string& id) const {
    for (const auto& r : reports_)
        if (r["id"] == id) return read_file(folder() + "/" + id + ".txt");
    throw Refused("That report isn't there any more.");
}
}  // namespace ox::system
