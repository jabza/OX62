#include "updates.hpp"

#include <sys/random.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "clock.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "files.hpp"

namespace ox::system {
namespace {
constexpr const char* installer = "de.pengutronix.rauc.Installer";
constexpr double spare_room = 50e6;  // for everything else that writes meanwhile
constexpr int download_tries = 3;

std::vector<int> numbers(const std::string& version) {
    std::vector<int> out;
    for (size_t at = 0; at < version.size();) {
        const size_t dot = std::min(version.find('.', at), version.size());
        out.push_back(std::atoi(version.substr(at, dot - at).c_str()));
        at = dot + 1;
    }
    return out;
}

double room_on_card() {
    struct statvfs s {};
    return statvfs(paths::data("").c_str(), &s) ? 0 : double(s.f_bavail) * double(s.f_frsize);
}

// RAUC's own words are for programmers. Empty when it isn't one of those that it says before it writes
// anything.
std::string refusal(const std::string& error) {
    const auto has = [&](const char* part) { return error.find(part) != std::string::npos; };
    if (has("ignature") || has("verif")) return "This update isn't from OX62, so it wasn't installed.";
    if (has("ompatible")) return "This update is for another radio, so it wasn't installed.";
    if (has("ersion mismatch")) return "This update is older than your OX62, so it wasn't installed.";
    return "";
}
constexpr const char* not_written = "The card couldn't be written. The old version is still fine.";
}  // namespace

bool newer(const std::string& a, const std::string& b) {
    return numbers(a) > numbers(b);
}

namespace {
std::optional<Release> release_in(const json& j) {
    Release r;
    r.version = j.at("tag_name");
    if (r.version.starts_with("v")) r.version.erase(0, 1);
    if (r.version.empty() || r.version.find_first_not_of("0123456789.") != std::string::npos) return {};
    if (j.value("draft", false) || j.value("prerelease", false)) return {};
    // The first line of what's written about it says it in one sentence.
    if (j.contains("body") && j["body"].is_string()) r.what = j["body"];
    r.what = r.what.substr(0, r.what.find_first_of("\r\n"));
    if (r.what.size() > 200) r.what.clear();
    for (const auto& a : j.at("assets"))
        if (a.at("name") == "ox62-" + r.version + ".raucb")
            r.url = a.at("browser_download_url"), r.bytes = a.at("size");
    return r.url.empty() || r.bytes <= 0 ? std::nullopt : std::optional(r);
}
}  // namespace

std::optional<Release> newest_release(const std::string& text) {
    const json list = json::parse(text, nullptr, false);
    if (!list.is_array()) return {};
    std::optional<Release> newest;
    for (const auto& j : list) {
        try {
            const auto r = release_in(j);
            if (r && (!newest || newer(r->version, newest->version))) newest = r;
        } catch (const json::exception&) {
            // Not one of ours.
        }
    }
    return newest;
}

Updates::Updates(Bus& bus, Kept& kept, Units& units, Screen& screen, Trial& trial, Remote& rauc,
                 std::string version, std::string where, std::function<Power()> power,
                 std::function<void()> changed, UpdateTimes times)
    : loop_(bus.loop()),
      kept_(kept),
      units_(units),
      screen_(screen),
      trial_(trial),
      rauc_(rauc),
      version_(std::move(version)),
      where_(std::move(where)),
      power_(std::move(power)),
      changed_(std::move(changed)),
      times_(times) {
    rauc_.on_signal("org.freedesktop.DBus.Properties", "PropertiesChanged",
                    [this](const std::string&, const json& v) { on_progress(v.at(1)); });
    rauc_.on_signal(installer, "Completed", [this](const std::string&, const json& v) { on_completed(v); });
    installer_there_ = bus.on_presence(rauc_.name(), [this](bool there) {
        if (!there && installing()) finish(false, not_written);
        if (there) ask_what_starts_next();
    });
    if (where_.empty()) return;
    // Not all radios at once: up to an hour later, each at its own time.
    unsigned some = 0;
    if (getrandom(&some, sizeof some, 0) != sizeof some) some = 0;
    look_later(times_.first_look + times_.first_look * (some % 1000) * 30 / 1000);
}

std::string Updates::file() const {
    return paths::data("updates/ox62-" + ready_->version + ".raucb");
}

// ---- Looking

void Updates::look_later(Millis when) {
    loop_.cancel(next_look_);
    next_look_ = loop_.after(when, [this] {
        next_look_ = 0;
        check(false);
    });
}

void Updates::check(bool asked) {
    if (where_.empty()) throw Refused("This version was made without a place to look for updates.");
    if (progress_.job.is_object()) {
        if (asked) throw Refused("It's busy with an update.");
        return look_later(times_.again_after_failure);
    }
    if (asked) progress_ = {{{"what", "check"}}, nullptr};
    fetch_ = std::make_unique<Fetch>(loop_, Request{where_}, nullptr,
                                     [this, asked](const Fetched& f) { on_release(f, asked); });
    changed_();
}

void Updates::on_release(const Fetched& f, bool asked) {
    fetch_.reset();
    const auto release = f.ok ? newest_release(f.text) : std::nullopt;
    look_later(f.ok ? times_.look_every : times_.again_after_failure);
    if (f.ok) {
        looked_ = true;
        kept_.set("update_checked", int64_t(clock_now()));
        ready_ = release && newer(release->version, version_) && release->version != restart_to_
                     ? release
                     : std::nullopt;
    }
    if (!asked) return changed_();
    if (!f.ok) return finish(false, "Couldn't reach the internet. Try again later.");
    finish(true, ready_ ? "OX62 " + ready_->version + " is ready to install." : "OX62 is up to date.");
}

// ---- Installing

void Updates::install() {
    if (progress_.job.is_object()) throw Refused("It's busy with an update.");
    if (!ready_) throw Refused(looked_ ? "OX62 is up to date." : "Check for updates first.");
    if (trial_.mine().empty()) throw Refused("This isn't a radio, so nothing can be installed.");
    const Power power = power_();
    if (power.percent < 20 && !power.plugged_in) throw Refused("Plug the radio in first.");

    const auto folder = std::filesystem::path(file()).parent_path();
    std::filesystem::create_directories(folder);
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        if (entry.path() != file()) std::filesystem::remove_all(entry.path());
    std::error_code e;
    const auto size = std::filesystem::file_size(file(), e);
    had_ = e ? 0 : double(size);
    if (room_on_card() < ready_->bytes - had_ + spare_room)
        throw Refused("The card is too full. Delete some recordings first.");

    tries_ = 0;
    progress_.result = nullptr;
    download_began_ = clock_now();
    download();
}

void Updates::download() {
    ++tries_;
    progress_.job = {{"what", "ox62"},
                     {"version", ready_->version},
                     {"step", "download"},
                     {"percent", 0},
                     {"left_s", nullptr}};
    changed_();
    std::error_code e;
    if (double(std::filesystem::file_size(file(), e)) == ready_->bytes && !e) return hand_over();
    fetch_ = std::make_unique<Fetch>(
        loop_, Request{ready_->url, file()},
        [this](double got, double) {
            progress_.job["percent"] = int(100 * got / ready_->bytes);
            const double speed = (got - had_) / std::max(clock_now() - download_began_, 1.0);
            progress_.job["left_s"] = speed > 0 ? json(int((ready_->bytes - got) / speed)) : json();
            changed_();
        },
        [this](const Fetched& f) {
            fetch_.reset();
            std::error_code e;
            const double size = double(std::filesystem::file_size(file(), e));
            if (f.ok && size == ready_->bytes) return hand_over();
            // What came doesn't fit, so going on from it won't help either.
            if (size > ready_->bytes || (f.ok && size != ready_->bytes)) std::filesystem::remove(file(), e);
            if (tries_ < download_tries) {
                again_ = loop_.after(times_.go_on_after, [this] { download(); });
                return;
            }
            finish(false, f.status == 0 && had_ == size ? "Couldn't reach the internet. Try again later."
                                                        : "The download stopped.");
        });
}

void Updates::hand_over() {
    progress_.job["step"] = "install";
    progress_.job["percent"] = 0;
    progress_.job["left_s"] = nullptr;
    changed_();
    // From now on there is nothing to go back to. It's kept before the first byte is written, so it's also
    // true when the power goes meanwhile.
    written_over_ = trial_.version_on(trial_.other());
    trial_.on_other("");
    rauc_.call("/", installer, "InstallBundle", "sa{sv}", {file(), json::object()}, [this](const Reply& r) {
        if (!r.ok && installing()) failed(r.text);
    });
}

void Updates::failed(const std::string& error) {
    const std::string words = refusal(error);
    if (!words.empty()) trial_.on_other(written_over_);
    finish(false, words.empty() ? not_written : words);
}

bool Updates::installing() const {
    return progress_.job.is_object() && progress_.job.value("step", "") == "install";
}

void Updates::on_progress(const json& changed) {
    if (!installing() || !changed.contains("Progress")) return;
    progress_.job["percent"] = changed["Progress"].at(0);
    changed_();
}

void Updates::on_completed(int result) {
    if (!installing()) return;
    if (result != 0) {
        rauc_.get("/", installer, [this](const Reply& r) {
            if (installing()) failed(r.ok ? r.value.value("LastError", "") : "");
        });
        return;
    }
    restart_to_ = ready_->version;
    next_copy_ = trial_.other();
    trial_.installed(restart_to_);
    finish(true, "OX62 " + restart_to_ + " is installed. It starts when you restart.");
}

void Updates::finish(bool ok, const std::string& words) {
    const std::string what = progress_.job.is_object() ? progress_.job["what"].get<std::string>() : "ox62";
    if (installing()) {
        // It's on the other copy now, or it's no good.
        std::error_code e;
        std::filesystem::remove(file(), e);
        if (ok) ready_.reset();
    }
    progress_ = {nullptr, {{"what", what}, {"ok", ok}, {"words", words}}};
    screen_.tell(words, ok ? "ok" : "warn");
    changed_();
}

void Updates::stop() {
    if (!progress_.job.is_object()) return;
    // The copy that runs isn't touched, whenever this comes. The startup code was told to leave the other one
    // alone before RAUC wrote the first byte of it.
    if (installing()) units_.stop("rauc.service");
    fetch_.reset();
    loop_.cancel(again_);
    progress_ = {};
    changed_();
}

// ---- Going back

// RAUC knows, and answers with a name of ours: system.0 is copy A. It runs from a minute after the start at
// the latest, when Trial needs it.
void Updates::ask_what_starts_next() {
    if (trial_.mine().empty()) return;
    rauc_.call("/", installer, "GetPrimary", "", json::array(), [this](const Reply& r) {
        const std::string name = r.ok && r.value.is_string() ? r.value.get<std::string>() : "";
        next_copy_ = name == "system.0" ? "A" : name == "system.1" ? "B" : "";
        if (next_copy_ == trial_.other()) trial_.other_starts_next();
        changed_();
    });
}

void Updates::stay() {
    if (progress_.job.is_object()) throw Refused("It's busy with an update.");
    if (trial_.mine().empty()) throw Refused("There's only one version on this computer.");
    rauc_.call("/", installer, "Mark", "ss", {"active", "booted"}, [this](const Reply& r) {
        if (!r.ok) return finish(false, "That didn't work. Try again.");
        // One that was installed and hasn't started yet stays on the card, for Go back a version.
        restart_to_.clear();
        next_copy_ = trial_.mine();
        trial_.back_by_hand();
        finish(true, "The radio stays on OX62 " + version_ + ".");
    });
}

void Updates::go_back() {
    if (progress_.job.is_object()) throw Refused("It's busy with an update.");
    if (!status()["spare"].is_object()) throw Refused("There's no older version on the card.");
    rauc_.call("/", installer, "Mark", "ss", {"active", "other"}, [this](const Reply& r) {
        if (!r.ok) return finish(false, "Couldn't go back. Nothing was changed.");
        trial_.back_by_hand();
        // The other copy's own settings come back by themselves when it starts.
        units_.reboot();
    });
}

json Updates::status() const {
    json out = {{"ox62", version_},     {"ready", nullptr},          {"spare", nullptr},
                {"restart", nullptr},   {"next_start", nullptr},     {"checked", kept_.get("update_checked")},
                {"job", progress_.job}, {"result", progress_.result}};
    if (ready_)
        out["ready"] = {{"version", ready_->version}, {"what", ready_->what}, {"bytes", ready_->bytes}};
    const std::string next = next_copy_ == trial_.mine() ? version_ : trial_.version_on(next_copy_);
    if (!next_copy_.empty() && !next.empty()) out["next_start"] = next;
    if (!restart_to_.empty()) {
        out["restart"] = restart_to_;
    } else if (const std::string old = trial_.version_on(trial_.other());
               !old.empty() && !trial_.other_failed()) {
        out["spare"] = {{"version", old}, {"settings_from", nullptr}};
        struct stat s {};
        if (!stat(place("/var/lib/system-copies/settings-" + trial_.other() + ".db").c_str(), &s))
            out["spare"]["settings_from"] = int64_t(s.st_mtim.tv_sec);
    }
    return out;
}
}  // namespace ox::system
