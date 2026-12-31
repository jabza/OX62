#include "backup.hpp"

#include <fcntl.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <ctime>
#include <filesystem>
#include <memory>

#include "clock.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"
#include "stick.hpp"
#include "updates.hpp"
#include "xgf.hpp"

namespace ox::system {
namespace {
namespace fs = std::filesystem;
constexpr size_t biggest = 64 << 20;
constexpr size_t kept_on_card = 5;
constexpr const char* ending = ".backup";
const char* const damaged = "This file is damaged.";

std::string folder() {
    return paths::data("backups");
}

std::string here(const char* format, time_t time) {
    tm t{};
    localtime_r(&time, &t);
    char text[60];
    std::strftime(text, sizeof text, format, &t);
    return text;
}

// Never through a link: on a stick, or in a folder of the Web server's, one could lead anywhere.
std::string read_plain_file(const std::string& path, size_t most) {
    const int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    struct stat s {};
    std::string out;
    if (fd >= 0 && fstat(fd, &s) == 0 && S_ISREG(s.st_mode)) {
        out.resize(std::min(size_t(s.st_size), most));
        size_t at = 0;
        for (ssize_t n; at < out.size() && (n = read(fd, out.data() + at, out.size() - at)) > 0;)
            at += size_t(n);
        out.resize(at);
    }
    if (fd >= 0) close(fd);
    return out;
}

void give_to(const std::string& path, const char* user) {
    if (const passwd* p = getpwnam(user))
        if (chown(path.c_str(), p->pw_uid, gid_t(-1))) log_warning(path + " couldn't be given to " + user);
}

json about(const std::string& tar) {
    const auto files = read_tar(tar, true);
    if (files.empty() || files[0].first != "about.json") return nullptr;
    json j = json::parse(files[0].second, nullptr, false);
    const bool right = j.is_object() && j.value("ox62", json()).is_string() &&
                       j.value("time", json()).is_number() && j.value("contents", json()).is_array() &&
                       j.value("parts", json()).is_object();
    return right ? j : json();
}

// Everything in it but about.json, once that says that it's all there and as it was. Refuses it otherwise.
std::vector<TarFile> parts_of(const std::string& tar, const std::string& version, json& about_it) {
    about_it = about(tar);
    auto files = read_tar(tar);
    if (about_it.is_null() || files.empty()) throw Refused(damaged);
    files.erase(files.begin());
    if (files.size() != about_it["parts"].size()) throw Refused(damaged);
    for (const auto& [name, content] : files)
        if (about_it["parts"].value(name, json()) != sha256(content)) throw Refused(damaged);
    if (newer(about_it["ox62"], version)) throw Refused("This backup is from a newer OX62. Update first.");
    return files;
}

json files_in(const std::string& where, const std::string& in) {
    std::vector<json> out;
    std::error_code e;
    for (const auto& entry : fs::directory_iterator(in, e)) {
        const std::string name = entry.path().filename();
        if (!name.ends_with(ending) || name.starts_with(".")) continue;
        const json a = about(read_plain_file(entry.path(), 64 << 10));
        struct stat s {};
        if (a.is_null() || lstat(entry.path().c_str(), &s)) continue;
        out.push_back({{"id", where + "/" + name},
                       {"where", where},
                       {"name", name},
                       {"time", a["time"]},
                       {"version", a["ox62"]},
                       {"contents", a["contents"]},
                       {"bytes", s.st_size}});
    }
    std::ranges::sort(out, std::greater(), [](const json& f) { return f["time"].get<double>(); });
    return out;
}

// What goes into a backup from a folder: each file by a name of our own choosing or one that stays in the
// folder.
struct Folder {
    std::string start, path;
    const char* owner;
    bool (*right)(const std::string& name, const std::string& content);
};

std::vector<Folder> folders() {
    return {{"messages/", paths::data("messages"), "ox62-sound",
             [](const std::string& name, const std::string&) {
                 return name == "messages.json" ||
                        (name.size() == 5 && name[0] >= '1' && name[0] <= '9' && name.ends_with(".wav"));
             }},
            // The Wi-Fi networks, with their passwords.
            {"networks/", place("/var/lib/NetworkManager/system-connections"), "root",
             [](const std::string& name, const std::string& content) {
                 return name.find('/') == std::string::npos && !name.starts_with(".") &&
                        name.ends_with(".nmconnection") && content.find("\ntype=wifi\n") != std::string::npos;
             }}};
}

void take_folder(const Folder& f, std::vector<TarFile>& parts) {
    std::error_code e;
    for (const auto& entry : fs::directory_iterator(f.path, e)) {
        const std::string name = entry.path().filename(), content = read_plain_file(entry.path(), biggest);
        if (f.right(name, content)) parts.emplace_back(f.start + name, content);
    }
}

void put_folder(const Folder& f, const std::vector<TarFile>& parts) {
    for (const auto& [full, content] : parts) {
        if (!full.starts_with(f.start) || !f.right(full.substr(f.start.size()), content)) continue;
        const std::string file = f.path + "/" + full.substr(f.start.size());
        write_file(file, content, 0600);
        give_to(file, f.owner);
    }
}
}  // namespace

Backup::Backup(Bus& bus, Settings& settings, Kept& kept, Screen& screen, std::string version,
               std::function<void()> changed, std::function<void()> restart)
    : loop_(bus.loop()),
      settings_(settings),
      kept_(kept),
      screen_(screen),
      version_(std::move(version)),
      changed_(std::move(changed)),
      restart_(std::move(restart)),
      settings_service_(bus, "Settings"),
      logbook_(bus, "Logbook"),
      work_(loop_),
      looking_(loop_) {
    look_again();
    loop_.every(Millis(3000), [this] {
        if (Stick::plugged_in() != stick_) look_again();
    });
    const std::string back = kept_.get("brought_back", "");
    if (back.empty()) return;
    kept_.set("brought_back", nullptr);
    // When there's a screen to say it on.
    loop_.after(Millis(5000), [this, back] { screen_.tell("Everything from " + back + " is back.", "ok"); });
}

void Backup::look_again() {
    if (looking_.busy()) {
        look_after_ = true;
        return;
    }
    stick_ = Stick::plugged_in();
    looking_.run(
        [] {
            json all = files_in("card", folder());
            const Stick stick(false);
            if (!stick.folder().empty())
                for (auto& f : files_in("usb", stick.folder())) all.push_back(f);
            return all;
        },
        [this](const Answer& a) {
            if (a.ok) files_ = a.value;
            changed_();
            if (std::exchange(look_after_, false)) look_again();
        });
}

json Backup::list() const {
    return {{"files", files_}, {"job", progress_.job}, {"result", progress_.result}};
}

std::string Backup::name_of(const std::string& id) const {
    for (const auto& f : files_)
        if (f["id"] == id) return f["name"];
    throw Refused("That backup isn't there any more.");
}

void Backup::begin(const char* what) {
    if (progress_.job.is_object()) throw Refused("It's busy with another backup.");
    progress_ = {{{"what", what}}, nullptr};
    changed_();
}

void Backup::finish(const char* what, bool ok, const std::string& words) {
    progress_ = {nullptr, {{"what", what}, {"ok", ok}, {"words", words}}};
    screen_.tell(words, ok ? "ok" : "warn");
    look_again();
}

// ---- Saving

void Backup::collect(What what, std::function<void(std::vector<TarFile>)> done) {
    // Reads what a service has left for us, and takes it away again.
    const auto take = [](const char* name) {
        const std::string file = paths::data(std::string("backup/") + name);
        TarFile out{name, read_plain_file(file, biggest)};
        std::error_code e;
        fs::remove(file, e);
        return out;
    };
    settings_service_.change("export", {{"memories", what.memories}, {"passwords", what.passwords}},
                             [this, take, what, done](const Answer& a) {
                                 std::vector<TarFile> parts;
                                 if (a.ok) parts.push_back(take("settings.db"));
                                 if (!a.ok || parts[0].second.empty()) return done({});
                                 for (const auto& f : folders())
                                     if (what.passwords || f.start != "networks/") take_folder(f, parts);
                                 if (!what.logbook) return done(parts);
                                 logbook_.change("export", json::object(),
                                                 [take, parts, done](const Answer& a) mutable {
                                                     if (a.ok) parts.push_back(take("logbook.db"));
                                                     if (!a.ok || parts.back().second.empty())
                                                         return done({});
                                                     done(parts);
                                                 });
                             });
}

void Backup::put_together(What what, std::vector<TarFile> parts, const std::string& where,
                          std::function<void(const Answer&)> done) {
    const time_t now = time(nullptr);
    json contents = json::array({"settings"}), sums = json::object();
    if (what.memories) contents.push_back("memories");
    if (what.logbook) contents.push_back("logbook");
    if (what.passwords) contents.push_back("passwords");
    for (const auto& [name, content] : parts) sums[name] = sha256(content);
    const json about{{"ox62", version_}, {"time", now}, {"contents", contents}, {"parts", sums}};
    parts.insert(parts.begin(), {"about.json", about.dump(1)});

    work_.run(
        [parts = std::move(parts), where, base = "ox62-" + here("%Y-%m-%d-%H%M", now)] {
            const bool usb = where == "usb";
            const Stick stick(true);
            if (usb && stick.folder().empty()) throw Refused("Plug in a USB stick first.");
            const std::string in = usb ? stick.folder() : folder();
            std::string name = base;
            for (int n = 2; fs::exists(in + "/" + name + ending); ++n) name = base + "-" + std::to_string(n);
            const std::string file = in + "/" + name + ending;
            try {
                fs::create_directories(in);
                write_file(file, make_tar(parts), 0400);
            } catch (const std::exception& e) {
                log_warning(e.what());
                throw Refused(usb ? "The USB stick couldn't be written." : "The card couldn't be written.");
            }
            if (!usb) {
                // The Web server lets you download it. MCP is in the same group as the others, so the group
                // can't.
                give_to(file, "ox62-web");
                const json all = files_in("card", in);
                for (size_t i = kept_on_card; i < all.size(); ++i)
                    fs::remove(in + "/" + all[i]["name"].get<std::string>());
            }
            return json(name + ending);
        },
        std::move(done));
}

void Backup::save() {
    begin("save");
    const What what{settings_.get("system.backup_memories", true),
                    settings_.get("system.backup_logbook", true),
                    settings_.get("system.backup_passwords", false)};
    collect(what, [this, what](std::vector<TarFile> parts) {
        if (parts.empty()) return finish("save", false, "The card couldn't be written.");
        const std::string where = settings_.get("system.backup_to", std::string("card"));
        put_together(what, std::move(parts), where, [this, where](const Answer& a) {
            if (!a.ok) return finish("save", false, a.error);
            finish("save", true,
                   where == "usb" ? "Saved on the USB stick."
                                  : "Saved on the card. Download it from the web page too.");
        });
    });
}

// ---- Bringing back

void Backup::bring_back(const std::string& id, bool at_radio) {
    const std::string name = name_of(id);
    begin("bring_back");
    const auto parts = std::make_shared<std::vector<TarFile>>();
    work_.run(
        [this, id, name, parts] {
            const bool usb = id.starts_with("usb/");
            const Stick stick(false);
            if (usb && stick.folder().empty()) throw Refused("Plug in a USB stick first.");
            json about_it;
            *parts = parts_of(read_plain_file((usb ? stick.folder() : folder()) + "/" + name, biggest),
                              version_, about_it);
            return about_it["time"];
        },
        [this, at_radio, parts](const Answer& a) {
            if (!a.ok) return finish("bring_back", false, a.error);
            const std::string day = here("%-d %B", a.value.get<time_t>());
            // First one of how it is now, always on the card.
            const What what{true, true, settings_.get("system.backup_passwords", false)};
            collect(what, [this, what, parts, at_radio, day](std::vector<TarFile> now) {
                if (now.empty())
                    return finish("bring_back", false, "The card couldn't be written. Nothing was changed.");
                put_together(what, std::move(now), "card", [this, parts, at_radio, day](const Answer& a) {
                    if (!a.ok) return finish("bring_back", false, a.error);
                    put_back(*parts, at_radio, day);
                });
            });
        });
}

// Settings and the Logbook each take in their own part, from a file that we leave for them.
void Backup::put_back(const std::vector<TarFile>& parts, bool at_radio, const std::string& day) {
    bool logbook = false;
    try {
        fs::create_directories(paths::data("backup"));
        for (const auto& part : parts) {
            if (part.first != "settings.db" && part.first != "logbook.db") continue;
            const std::string file = paths::data("backup/" + part.first);
            write_file(file, part.second, 0600);
            give_to(file, "ox62-settings");
            logbook |= part.first == "logbook.db";
        }
    } catch (const std::exception& e) {
        log_warning(e.what());
        return finish("bring_back", false, "The card couldn't be written. Nothing was changed.");
    }
    const auto end = [this, parts, day] {
        try {
            for (const auto& f : folders()) put_folder(f, parts);
        } catch (const std::exception& e) {
            log_warning(e.what());
        }
        kept_.set("brought_back", day);
        try {
            restart_();
        } catch (const Refused&) {
            // Not now: the radio chip's firmware is being written.
            finish("bring_back", true, "It's back when you have switched off and on.");
        }
    };
    settings_service_.change("import", {{"at_radio", at_radio}}, [this, logbook, end](const Answer& a) {
        if (!a.ok) return finish("bring_back", false, a.error);
        if (!logbook) return end();
        logbook_.change("import", json::object(), [this, end](const Answer& a) {
            if (!a.ok) return finish("bring_back", false, a.error);
            end();
        });
    });
}

// ---- The files

void Backup::remove(const std::string& id) {
    const std::string name = name_of(id);
    begin("delete");
    work_.run(
        [id, name] {
            const bool usb = id.starts_with("usb/");
            const Stick stick(true);
            fs::remove((usb ? stick.folder() : folder()) + "/" + name);
            return json();
        },
        [this](const Answer&) {
            progress_ = {};
            look_again();
        });
}

void Backup::add(const std::string& name) {
    if (name.empty() || name.starts_with(".") || name.find('/') != std::string::npos) throw Refused(damaged);
    const std::string from = paths::run(name), tar = read_plain_file(from, biggest);
    std::error_code e;
    fs::remove(from, e);
    json about_it;
    parts_of(tar, version_, about_it);
    // Under a name of ours, from what is in it.
    const std::string to =
        folder() + "/ox62-" + here("%Y-%m-%d-%H%M", about_it["time"].get<time_t>()) + ending;
    fs::create_directories(folder());
    write_file(to, tar, 0400);
    give_to(to, "ox62-web");
    look_again();
}
}  // namespace ox::system
