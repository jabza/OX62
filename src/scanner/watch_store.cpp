#include "watch_store.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "common/bus.hpp"
#include "common/log.hpp"

namespace ox::scanner {
namespace fs = std::filesystem;
namespace {
constexpr const char* notes = "watch.jsonl";
constexpr double bytes_a_second = 48'000;  // as Sound writes them: 24 kHz, 16 bits
constexpr const char* went_off = "Stopped: the radio was switched off";

json to_json(const WatchMark& m) {
    return {
        {"n", m.n},      {"row", m.row}, {"from", m.from}, {"seconds", m.seconds}, {"peak_dbm", m.peak_dbm},
        {"file", m.file}};
}

WatchMark mark_from(const json& j) {
    WatchMark m;
    m.n = j.at("n");
    m.row = j.at("row");
    m.from = j.at("from");
    m.seconds = j.at("seconds");
    m.peak_dbm = j.at("peak_dbm");
    m.file = j.at("file");
    return m;
}

json first_line(const Watch& w) {
    json rows = json::array();
    for (const WatchRow& r : w.rows) rows.push_back({{"hz", r.hz}, {"mode", r.mode}, {"name", r.name}});
    return {{"from", w.from}, {"until", w.until}, {"by_mcp", w.by_mcp}, {"rows", rows}};
}

// One line of the file. ended is where the watch was last seen alive.
void take_line(Watch& w, const json& j) {
    if (j.contains("rows")) {
        w.from = w.ended = j.at("from");
        w.until = j.at("until");
        w.by_mcp = j.at("by_mcp");
        for (const json& r : j.at("rows")) w.rows.push_back({r.at("hz"), r.at("mode"), r.at("name")});
    } else if (j.contains("mark")) {
        WatchMark m = mark_from(j["mark"]);
        if (m.row >= w.rows.size()) return;
        w.ended = std::max(w.ended, m.from + static_cast<int64_t>(m.seconds));
        if (WatchMark* old = w.mark(m.n))
            *old = m;
        else
            w.marks.push_back(m);
    } else if (j.contains("here")) {
        w.ended = std::max(w.ended, j["here"].get<int64_t>());
    } else if (j.contains("saved")) {
        if (WatchMark* m = w.mark(j["saved"])) m->saved = true;
    } else if (j.contains("gone")) {
        std::erase_if(w.marks, [&](const WatchMark& m) { return m.n == j["gone"]; });
    } else if (j.contains("state")) {
        w.state = j["state"];
        w.why = j.at("why");
        w.ended = j.at("at");
    }
}
}  // namespace

WatchMark* Watch::mark(int n) {
    const auto m = std::find_if(marks.begin(), marks.end(), [n](const WatchMark& x) { return x.n == n; });
    return m == marks.end() ? nullptr : &*m;
}

WatchStore::WatchStore(std::string folder, std::function<int64_t()> free_bytes, WatchLimits limits)
    : folder_(std::move(folder)), free_bytes_(std::move(free_bytes)), limits_(limits) {
    std::error_code none;
    fs::create_directories(folder_, none);
    for (const auto& entry : fs::directory_iterator(folder_, none)) {
        const std::string id = entry.path().filename();
        if (!entry.is_directory(none) || id.find_first_not_of("0123456789") != id.npos) continue;
        // The power went while it was being deleted. Its recordings would stay on the card for ever.
        if (!fs::exists(entry.path() / notes, none)) {
            fs::remove_all(entry.path(), none);
            continue;
        }
        try {
            if (auto w = read(id)) all_.push_back(std::move(*w));
        } catch (const std::exception& e) {
            log_warning("a watch can't be read, so it's left out: " + std::string(e.what()));
        }
    }
    std::sort(all_.begin(), all_.end(), [](const Watch& a, const Watch& b) {
        return std::pair(a.from, a.id) > std::pair(b.from, b.id);
    });
}

std::optional<Watch> WatchStore::read(const std::string& id) {
    const std::string path = folder_ + "/" + id + "/" + notes;
    std::ifstream in(path, std::ios::binary);
    std::string all((std::istreambuf_iterator<char>(in)), {});
    // The last line may be half there. What comes after it has to begin on a line of its own.
    const size_t end = all.rfind('\n');
    if (end == all.npos) return {};
    if (end + 1 < all.size()) {
        all.resize(end + 1);
        if (truncate(path.c_str(), static_cast<off_t>(all.size())) != 0) return {};
    }
    Watch w;
    w.id = id;
    size_t at = 0;
    for (size_t to; (to = all.find('\n', at)) != all.npos; at = to + 1) {
        const json line = json::parse(all.begin() + static_cast<std::ptrdiff_t>(at),
                                      all.begin() + static_cast<std::ptrdiff_t>(to), nullptr, false);
        try {
            if (line.is_object()) take_line(w, line);
        } catch (const json::exception&) {
            log_warning("a line of watch " + id + " can't be read, so it's left out");  // and not the night
        }
    }
    if (w.rows.empty()) return {};
    for (WatchMark& m : w.marks) {
        std::error_code none;
        if (m.file.empty()) continue;
        const auto bytes = fs::file_size(file_path(w, m.file), none);
        if (none) m.file.clear();
        // The one under way when the power went.
        if (!none && m.seconds == 0) m.seconds = static_cast<double>(bytes) / bytes_a_second;
    }
    if (w.state == "running") {
        w.state = "stopped";
        w.why = went_off;
    }
    return w;
}

Watch* WatchStore::find(const std::string& id) {
    const auto w = std::find_if(all_.begin(), all_.end(), [&](const Watch& x) { return x.id == id; });
    return w == all_.end() ? nullptr : &*w;
}

Watch* WatchStore::running() {
    return !all_.empty() && all_.front().state == "running" ? &all_.front() : nullptr;
}

bool WatchStore::add_line(const std::string& id, const json& line) {
    const std::string text = line.dump(-1, ' ', false, json::error_handler_t::replace) + "\n";
    const int fd =
        open((folder_ + "/" + id + "/" + notes).c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0640);
    if (fd < 0) return false;
    const off_t before = lseek(fd, 0, SEEK_END);
    const bool all = ::write(fd, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    // Half a line would spoil the next one too.
    const bool right = all && fdatasync(fd) == 0;
    if (!right && ftruncate(fd, before) != 0) log_warning("the card can't be written");
    close(fd);
    return right;
}

void WatchStore::begin(Watch watch) {
    while (all_.size() >= limits_.watches) remove(all_.back().id);
    int64_t number = watch.from;
    while (fs::exists(folder_ + "/" + std::to_string(number))) ++number;
    watch.id = std::to_string(number);
    const std::string path = folder_ + "/" + watch.id;
    // Sound writes the recordings, so the group may too.
    std::error_code e;
    if (!fs::create_directory(path, e) || chmod(path.c_str(), 0775) != 0 ||
        !add_line(watch.id, first_line(watch))) {
        fs::remove_all(path, e);
        throw Refused("The card can't be written.");
    }
    all_.insert(all_.begin(), std::move(watch));
}

void WatchStore::write(const WatchMark& mark) {
    Watch* w = running();
    if (!w) return;
    if (WatchMark* old = w->mark(mark.n))
        *old = mark;
    else if (full())
        return;
    else
        w->marks.push_back(mark);
    add_line(w->id, {{"mark", to_json(mark)}});
}

void WatchStore::still_here(int64_t utc) {
    if (const Watch* w = running()) add_line(w->id, {{"here", utc}});
}

void WatchStore::end(const std::string& state, const std::string& why, int64_t utc) {
    Watch* w = running();
    if (!w) return;
    w->state = state;
    w->why = why;
    w->ended = utc;
    add_line(w->id, {{"state", state}, {"why", why}, {"at", utc}});
}

bool WatchStore::full() {
    const Watch* now = running();
    return now && now->marks.size() >= limits_.marks;
}

int64_t WatchStore::bytes_of(const std::string& id) const {
    int64_t sum = 0;
    std::error_code none;
    for (const auto& entry : fs::directory_iterator(folder_ + "/" + id, none)) {
        const auto bytes = entry.file_size(none);
        if (!none) sum += static_cast<int64_t>(bytes);
    }
    return sum;
}

bool WatchStore::room_to_record() {
    const Watch* now = running();
    if (!now || bytes_of(now->id) >= limits_.one) return false;
    const auto together = [this] {
        int64_t sum = 0;
        for (const Watch& w : all_) sum += bytes_of(w.id);
        return sum;
    };
    while (all_.size() > 1 && together() >= limits_.all) remove(all_.back().id);
    return free_bytes_() >= limits_.keep_free;
}

std::string WatchStore::file_path(const Watch& watch, const std::string& file) const {
    return folder_ + "/" + watch.id + "/" + file;
}

void WatchStore::saved(const std::string& id, int n) {
    Watch* w = find(id);
    WatchMark* m = w ? w->mark(n) : nullptr;
    if (!m) return;
    m->saved = true;
    add_line(id, {{"saved", n}});
}

void WatchStore::remove(std::string id) {
    if (!find(id)) return;
    std::error_code e;
    fs::remove(folder_ + "/" + id + "/" + notes, e);  // first, so that half a watch is known for one
    fs::remove_all(folder_ + "/" + id, e);
    if (e) log_warning("watch " + id + " can't be deleted: " + e.message());
    std::erase_if(all_, [&](const Watch& w) { return w.id == id; });
}

void WatchStore::remove(const std::string& id, int n) {
    Watch* w = find(id);
    const WatchMark* m = w ? w->mark(n) : nullptr;
    if (!m) return;
    std::error_code e;
    if (!m->file.empty()) fs::remove(file_path(*w, m->file), e);
    add_line(id, {{"gone", n}});
    std::erase_if(w->marks, [n](const WatchMark& x) { return x.n == n; });
}
}  // namespace ox::scanner
