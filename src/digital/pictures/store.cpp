#include "store.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <utility>

#include "common/bus.hpp"
#include "common/log.hpp"

namespace ox::digital {
namespace {
namespace fs = std::filesystem;

constexpr size_t most_pictures = 500, most_charts = 200;
constexpr uintmax_t least_room = 500'000'000;
constexpr size_t biggest_upload = 10 << 20;
constexpr int own_longer_side = 1280;
constexpr size_t longest_name = 31, longest_note = 63;  // as a screenshot's

constexpr const char* chart = "chart-";
// The keywords of the texts. The first two are the PNG standard's, and Display uses them too.
constexpr const char *title = "Title", *description = "Description", *ours = "OX62";
constexpr const char* not_saved = "Couldn't save it. The card may be full.";

bool is_chart(const std::string& file) {
    return file.starts_with(chart);
}

std::string name_of(double time, int64_t hz) {
    const auto seconds = static_cast<std::time_t>(time);
    std::tm t{};
    gmtime_r(&seconds, &t);
    char name[64];
    std::snprintf(name, sizeof name, "%04d%02d%02d-%02d%02d%02d-%" PRId64 ".png", t.tm_year + 1900,
                  t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, hz);
    return name;
}

// When and where, or nothing if the name isn't one of ours.
std::optional<std::pair<double, int64_t>> read_name(std::string file) {
    if (is_chart(file)) file.erase(0, std::string(chart).size());
    std::tm t{};
    int64_t hz = 0;
    int end = 0;
    if (std::sscanf(file.c_str(), "%4d%2d%2d-%2d%2d%2d-%" SCNd64 ".png%n", &t.tm_year, &t.tm_mon, &t.tm_mday,
                    &t.tm_hour, &t.tm_min, &t.tm_sec, &hz, &end) != 7 ||
        end != static_cast<int>(file.size()))
        return {};
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    return std::pair(static_cast<double>(timegm(&t)), hz);
}

Texts texts_of(const Saved& s) {
    Texts out;
    if (!s.name.empty()) out[title] = s.name;
    if (!s.note.empty()) out[description] = s.note;
    out[ours] = json{{"kind", s.about.kind}, {"complete", s.about.complete}, {"yours", s.about.yours}}.dump(
        -1, ' ', false, json::error_handler_t::replace);
    return out;
}

void take_texts(Saved& s, const Texts& texts) {
    const auto text = [&](const char* keyword) {
        const auto it = texts.find(keyword);
        return it == texts.end() ? std::string() : it->second;
    };
    s.name = text(title);
    s.note = text(description);
    const json about = json::parse(text(ours), nullptr, false);
    if (!about.is_object()) return;
    if (const auto k = about.find("kind"); k != about.end() && k->is_string()) s.about.kind = *k;
    if (const auto c = about.find("complete"); c != about.end() && c->is_boolean()) s.about.complete = *c;
    if (const auto y = about.find("yours"); y != about.end() && y->is_boolean()) s.about.yours = *y;
}

std::map<std::string, Saved> read_folder(const std::string& folder) {
    std::map<std::string, Saved> out;
    std::error_code none;
    fs::create_directories(folder, none);
    for (const auto& entry : fs::directory_iterator(folder, none)) {
        const std::string file = entry.path().filename();
        if (file.ends_with(".new")) fs::remove(entry.path(), none);  // left when the power went
        const auto when = read_name(file);
        if (!when || !entry.is_regular_file(none)) continue;
        std::string beginning(4096, '\0');
        std::ifstream in(entry.path(), std::ios::binary);
        in.read(beginning.data(), std::ssize(beginning));
        beginning.resize(static_cast<size_t>(in.gcount()));
        const auto texts = texts_in(beginning);
        if (!texts) continue;
        Saved s{file, when->first, when->second, {}, "", "", static_cast<int64_t>(entry.file_size(none))};
        take_texts(s, *texts);
        out[file] = s;
    }
    return out;
}

// Never through a link, as in this folder one could lead anywhere.
std::string read_plain_file(const std::string& path, size_t most) {
    const int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return "";
    struct stat s {};
    std::string out;
    if (fstat(fd, &s) == 0 && S_ISREG(s.st_mode)) {
        if (s.st_size > static_cast<off_t>(most)) {
            close(fd);
            throw Refused("That picture is too big. 10 MB fit.");
        }
        out.resize(static_cast<size_t>(s.st_size));
        size_t at = 0;
        for (ssize_t n; at < out.size() && (n = read(fd, out.data() + at, out.size() - at)) > 0;)
            at += static_cast<size_t>(n);
        out.resize(at);
    }
    close(fd);
    return out;
}
}  // namespace

std::string read_whole(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Can't read " + path);
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_whole(const std::string& path, const std::string& bytes) {
    const std::string half = path + ".new";
    std::ofstream to(half, std::ios::binary);
    to.write(bytes.data(), std::ssize(bytes));
    to.close();
    std::error_code e;
    if (to) fs::rename(half, path, e);
    if (to && !e) return;
    fs::remove(half, e);
    throw std::runtime_error("Can't write " + path);
}

Store::Store(Loop& loop, std::string folder, std::function<void()> changed)
    : folder_(std::move(folder)), changed_(std::move(changed)), worker_(loop) {
    worker_.work([this] {
        worker_.tell([this, all = read_folder(folder_)]() mutable {
            all_.merge(all);
            changed_();
        });
    });
}

std::vector<Saved> Store::pictures() const {
    std::vector<Saved> out;
    for (auto it = all_.rbegin(); it != all_.rend(); ++it)
        if (!is_chart(it->first)) out.push_back(it->second);
    return out;
}

const Saved& Store::find(const std::string& file) const {
    const auto it = all_.find(file);
    if (it == all_.end()) throw Refused("That picture is already gone.");
    return it->second;
}

std::string Store::path(const std::string& file) const {
    return whole(find(file).file);
}

// Two of the same second: the later one is called by the next second that is free.
std::string Store::begin(double time, int64_t hz, bool a_chart) {
    for (;; ++time) {
        const std::string file = (a_chart ? chart : "") + name_of(time, hz);
        std::error_code none;
        if (!all_.contains(file) && !coming_.contains(file) && !fs::exists(whole(file), none)) {
            coming_.insert(file);
            return file;
        }
    }
}

void Store::put(const std::string& file, Raster picture, const About& about, bool last, Done done) {
    Saved s;
    const auto when = read_name(file).value();
    s.file = file;
    s.time = when.first;
    s.hz = when.second;
    s.about = about;
    ++writing_;
    worker_.work([this, s, last, done = std::move(done), picture = std::move(picture)]() mutable {
        std::string why;
        try {
            if (fs::space(folder_).available < least_room) {
                why = "The card is nearly full.";
            } else {
                const std::string png = png_of(picture, texts_of(s), last ? Squeeze::well : Squeeze::quickly);
                write_whole(whole(s.file), png);
                s.bytes = std::ssize(png);
            }
        } catch (const std::exception& error) {
            log_warning(std::string("Picture: ") + error.what());
            why = not_saved;
        }
        worker_.tell([this, s, last, done, why] {
            --writing_;
            if (last) coming_.erase(s.file);
            if (why.empty() && !dropped_.contains(s.file)) {
                const bool grew = !last && all_.contains(s.file);
                all_[s.file] = s;
                keep_few(is_chart(s.file));
                if (!grew) changed_();
            }
            if (done) done(why);
        });
    });
}

void Store::drop(const std::string& file) {
    coming_.erase(file);
    all_.erase(file);
    dropped_.insert(file);
    worker_.work([this, file] {
        std::error_code none;
        fs::remove(whole(file), none);
        worker_.tell([this, file] {
            dropped_.erase(file);
            changed_();
        });
    });
}

void Store::leave(const std::string& file) {
    coming_.erase(file);
}

// The oldest go first, and the person's own ones last.
void Store::keep_few(bool charts) {
    std::vector<std::pair<bool, std::string>> files;
    for (const auto& [file, s] : all_)
        if (is_chart(file) == charts && !coming_.contains(file)) files.emplace_back(s.about.yours, file);
    std::sort(files.begin(), files.end());
    const size_t most = charts ? most_charts : most_pictures;
    for (size_t i = most; i < files.size(); ++i) {
        const std::string& file = files[i - most].second;
        std::error_code none;
        fs::remove(whole(file), none);
        all_.erase(file);
    }
}

void Store::change(const std::string& file, const std::string& name, const std::string& note) {
    if (name.size() > longest_name) throw Refused("The name is too long. 31 letters fit.");
    if (note.size() > longest_note) throw Refused("The note is too long. 63 letters fit.");
    Saved s = find(file);
    if (coming_.contains(file)) throw Refused("Wait until the whole picture is here.");
    s.name = name;
    s.note = note;
    try {
        const std::string png = with_texts(read_whole(whole(file)), texts_of(s));
        write_whole(whole(file), png);
        s.bytes = std::ssize(png);
    } catch (const std::exception& error) {
        log_warning(std::string("Picture: ") + error.what());
        throw Refused(not_saved);
    }
    all_[file] = s;
    changed_();
}

void Store::remove(const std::string& file) {
    const std::string path = whole(find(file).file);
    if (coming_.contains(file)) throw Refused("Wait until the whole picture is here.");
    std::error_code error;
    if (fs::remove(path, error); error) {
        log_warning("Picture: can't delete " + file + ": " + error.message());
        throw Refused("Couldn't delete it.");
    }
    all_.erase(file);
    changed_();
}

void Store::add(const std::string& path, double time, Done done) {
    std::string bytes = read_plain_file(path, biggest_upload);
    if (!bytes.starts_with("\x89PNG") && !bytes.starts_with("\xff\xd8\xff"))
        throw Refused("That isn't a picture. JPEG and PNG work.");
    std::error_code none;
    fs::remove(path, none);
    const std::string file = begin(time, 0);
    worker_.work([this, file, done = std::move(done), bytes = std::move(bytes)] {
        auto picture = picture_in(bytes, own_longer_side);
        if (picture) picture = at_most(*picture, own_longer_side);
        worker_.tell([this, file, done, picture = std::move(picture)]() mutable {
            if (picture) return put(file, std::move(*picture), {"Your own", true, true}, true, done);
            drop(file);
            done("That picture is damaged.");
        });
    });
}
}  // namespace ox::digital
